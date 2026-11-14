"""Differential test of the plugin: compiles the games of two versions of the plugin into a test program
with deterministic mocks (Tests/harness), runs every game, every MAME/Supermodel/Flycast rom and the
windows of the Demul and M2Emulator games, and compares what each version asks: effects, writes to the
game memory, hooks, threads, settings. See Tests/README.md.

Usage: python Tests/difftest.py [--base REF] [--arch x86,x64] [--filter REGEX] [--quick] [--outputs all|plain]
                                [--jobs N] [--work DIR]
The base version is a commit (HEAD by default), the other one the working tree, changes included.
Exit code: 0 when every run is identical, 1 when some differ, 2 when a build fails.
"""
import argparse, ctypes, difflib, glob, hashlib, io, os, re, shutil, subprocess, sys, tarfile, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from ctypes import wintypes

TESTS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TESTS)
HARNESS = os.path.join(TESTS, 'harness')

# ---------------------------------------------------------------------------------------------------
# What is run: built from the sources of the working tree

# Windows of the Demul and M2Emulator games (None: no game window)
DEMUL_WINDOWS = ['FPS NASCAR', 'FPS Initial D Arcade Stage', 'FPS Smashing Drive', 'FPS Maximum Speed',
                 'FPS Faster Than Speed', 'FPS ATV Track', 'spg NASCAR', 'padDemul', None]
M2_WINDOWS = ['Sega Rally Championship', 'Daytona USA', 'Indianapolis 500 (Rev A, Deluxe)',
              'Sega Touring Car Championship (Rev A)', 'Over Rev', 'Super GT 24h', "Daytona USA '93 Edition",
              'Daytona USA (Saturn Ads)', 'Daytona USA Special Edition', 'Daytona USA Turbo', 'Daytona USA Turbo (Rev A)',
              'Daytona USA: GTX 2004', 'Daytona USA: To The Maxx', 'Sega Rally Championship (Rev B)',
              "Sega Rally Pro Drivin'", 'Indianapolis 500 (Rev A, Twin, Newer rev)',
              'Indianapolis 500 (Rev A, Twin, Older rev)', 'Sega Touring Car Championship',
              'Sega Touring Car Championship (Rev B)', 'Over Rev (Model 2B)', None]
EMULATOR_IDS = {'MAME_': 22, 'SUPERMODEL_': 34, 'FLYCAST': 60}
WINDOW_IDS = {'M2_Emulator', 'Demul_Emulator', 'Road_Fighters_3D'}

# Settings written in every FFBPlugin.ini: no log, no delay, no network, no message box
FIXED = {'Logging': 0, 'StartDelay': 0, 'MAMENetworkOutputs': 0, 'NetworkOutputsUdpPort': 0,
         'ForceShowDeviceGUIDMessageBox': 0, 'BeepWhenHook': 0, 'ProcessID': 0}
# Settings of the 'inputs' variant: the plugin writes the inputs of the wheel (Demul, M2Emulator, RF3D)
INPUTS = {'InputDeviceWheelEnable': 1, 'AutoCloseWindowError': 1, 'ShowAxisForSetup': 0, 'ShowButtonNumbersForSetup': 0}


def read(path):
    return open(path, encoding='utf-8-sig', errors='replace').read()


def game_ids(tree):
    """(name, id) of the games of GameFactory.cpp, except the emulators of outputs and of windows"""
    p = os.path.join(tree, 'FFBArcadePlugin', 'Core')
    ids = {m.group(1): int(m.group(2)) for m in re.finditer(r'constexpr int (\w+) = (-?\d+);', read(os.path.join(p, 'GameIds.h')))}
    names = re.findall(r'case (\w+):', read(os.path.join(p, 'GameFactory.cpp')))
    return [(n, ids[n]) for n in dict.fromkeys(names) if n not in EMULATOR_IDS and n not in WINDOW_IDS]


def window_games(tree):
    p = os.path.join(tree, 'FFBArcadePlugin', 'Core')
    ids = {m.group(1): int(m.group(2)) for m in re.finditer(r'constexpr int (\w+) = (-?\d+);', read(os.path.join(p, 'GameIds.h')))}
    return ids['Demul_Emulator'], ids['M2_Emulator'], ids['Road_Fighters_3D']


def roms(tree):
    """(rom, emulator id) of the table of EmulatorGames.cpp, and a rom the plugin does not know"""
    src = read(os.path.join(tree, 'FFBArcadePlugin', 'GameFiles', 'EmulatorGames.cpp'))
    src = src[src.index('games[] = {'):]
    result, emulator = [], None
    for line in src.splitlines():
        s = line.strip()
        section = {'// Supermodel': 34, '// MAME': 22, '// Flycast': 60}.get(s)
        if section:
            emulator = section
        elif s.startswith('{ {') and emulator:
            first = s[3:s.index('}')]
            for rom in re.findall(r'"((?:[^"\\]|\\.)*)"', first):
                result.append((rom.replace('\\n', '\n'), emulator))
    return result + [('unknownrom', 22)]


def output_names(trees, prefixed):
    """The output names the boards react to, in all the trees, each also with the mainpcb: prefix that
    MAME puts on the outputs of the main board of a game (unless not prefixed); and an output that no
    board reads"""
    names = set()
    for tree in trees:
        p = os.path.join(tree, 'FFBArcadePlugin')
        for f in glob.glob(os.path.join(p, 'Hardware', '*.cpp')) + glob.glob(os.path.join(p, 'GameFiles', 'MAME*.cpp')):
            for call in re.findall(r'Is\(\s*\w+\s*,\s*\{([^}]*)\}', read(f)):
                names.update(re.findall(r'"([^"]+)"', call))
    if prefixed:
        names |= {'mainpcb:' + n for n in names if ':' not in n}
    else:
        names = {n for n in names if ':' not in n}
    return sorted(names) + ['other_output']


def jobs_of(tree, quick):
    """(name, game id, rom, window, variant, seed, ticks) of every run"""
    seeds = (1,) if quick else (1, 2)
    jobs = []
    for seed in seeds:
        for variant in ('default', 'hashed'):
            for name, gid in game_ids(tree):
                jobs.append((f'g{gid}_{name}', gid, None, None, variant, seed, 3000))
            for rom, gid in roms(tree):
                safe = re.sub(r'[^A-Za-z0-9]', '_', rom.strip())
                jobs.append((f'rom{gid}_{safe}', gid, rom, None, variant, seed, 2500))
        demul, m2, rf3d = window_games(tree)
        for variant in (('default', 'inputs') if quick else ('default', 'hashed', 'inputs')):
            for i, w in enumerate(DEMUL_WINDOWS):
                jobs.append((f'g{demul}_Demul_w{i}', demul, None, w, variant, seed, 1500))
            for i, w in enumerate(M2_WINDOWS):
                jobs.append((f'g{m2}_M2_w{i}', m2, None, w, variant, seed, 1500))
            jobs.append((f'g{rf3d}_RoadFighters3D', rf3d, None, None, variant, seed, 1500))
    return jobs


def trace_name(job):
    return f'{job[0]}.{job[4]}.{job[5]}.txt'

# ---------------------------------------------------------------------------------------------------
# Build


def tool_paths():
    vswhere = os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'), 'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    vs = None
    if os.path.exists(vswhere):
        vs = subprocess.run([vswhere, '-latest', '-products', '*', '-property', 'installationPath'], capture_output=True, text=True).stdout.strip()
    vs = vs or r'C:\Program Files\Microsoft Visual Studio\2022\Community'
    packages = os.path.join(REPO, 'FFBArcadePlugin', 'packages')
    sdl = [d for d in glob.glob(os.path.join(packages, 'sdl2.nuget.*')) if '.redist.' not in d]
    redist = glob.glob(os.path.join(packages, 'sdl2.nuget.redist.*'))
    if not sdl or not redist:
        sys.exit('The SDL2 packages are missing in FFBArcadePlugin/packages: build the plugin once (it restores them).')
    return (os.path.join(vs, 'VC', 'Auxiliary', 'Build', 'vcvarsall.bat'), os.path.join(sorted(sdl)[-1], 'build', 'native'),
            os.path.join(sorted(redist)[-1], 'build', 'native', 'bin'))


def config_fields(config_h):
    """Paths of the int fields of ffb::Config (device1.force.min...)"""
    structs = {m.group(1): re.findall(r'^\s*(\w+)\s+(\w+);', m.group(2), re.M)
               for m in re.finditer(r'struct (\w+)\s*\{(.*?)\};', read(config_h), re.S)}

    def expand(struct, prefix):
        out = []
        for t, n in structs[struct]:
            if t == 'int':
                out.append(prefix + n)
            elif t in structs:
                out += expand(t, prefix + n + '.')
        return out
    return expand('Config', '')


RECORDERS = r'''
using ffb::Direction;

// The devices: each effect is a line of the trace
class RecordingWheel : public ffb::Wheel
{
public:
	void Constant(Direction d, double s) override { Trace("E Constant %d %.6f", (int)d, s); }
	void KeptConstant(Direction d, double s) override { Trace("E KeptConstant %d %.6f", (int)d, s); }
	void Spring(double s) override { Trace("E Spring %.6f", s); }
	void KeptSpring(double s) override { Trace("E KeptSpring %.6f", s); }
	void Friction(double s) override { Trace("E Friction %.6f", s); }
	void Inertia(double s) override { Trace("E Inertia %.6f", s); }
	void Damper(double s) override { Trace("E Damper %.6f", s); }
	void Triangle(double s, UINT32 l) override { Trace("E Triangle %.6f %u", s, l); }
	void SawtoothUp(double s, UINT32 l) override { Trace("E SawtoothUp %.6f %u", s, l); }
	void SawtoothDown(double s, UINT32 l) override { Trace("E SawtoothDown %.6f %u", s, l); }
	void Ramp(double a, double b, UINT32 l) override { Trace("E Ramp %.6f %.6f %u", a, b, l); }
	void RumbleTriggers(double a, double b, UINT32 l) override { Trace("E RumbleTriggers %.6f %.6f %u", a, b, l); }
	void Sine(UINT16 p, UINT16 f, double s, UINT32 l) override { Trace("E Sine %u %u %.6f %u", p, f, s, l); }
	void Rumble(double a, double b, UINT32 l) override { Trace("E Rumble %.6f %.6f %u", a, b, l); }
	void LeftRight(double a, double b, UINT32 l) override { Trace("E LeftRight %.6f %.6f %u", a, b, l); }
};

class RecordingDevice : public ffb::Device
{
	int n;
public:
	explicit RecordingDevice(int n) : n(n) {}
	void Sine(UINT16 p, UINT16 f, double s, UINT32 l) override { Trace("E Sine%d %u %u %.6f %u", n, p, f, s, l); }
	void Rumble(double a, double b, UINT32 l) override { Trace("E Rumble%d %.6f %.6f %u", n, a, b, l); }
	void LeftRight(double a, double b, UINT32 l) override { Trace("E LeftRight%d %.6f %.6f %u", n, a, b, l); }
};

static RecordingWheel recordingWheel;
static RecordingDevice recordingDevice2(2);
static RecordingDevice recordingDevice3(3);

void HarnessBindEffects() { ffb::UseDevices(recordingWheel, recordingDevice2, recordingDevice3); }
void* HarnessCreateGame(int id) { return CreateGame(id); }
void HarnessUpdate(void* game) { ((ffb::Game*)game)->Update(); }
int HarnessJoystick1() { return joystick_index1; }
int HarnessJoystick2() { return joystick_index2; }
'''


def write_support(tree, path):
    """support.cpp: the globals of DllMain.cpp the games use, devices that trace the effects, the game
    of a GameId (Core/GameFactory), the settings of ffb::Config"""
    p = os.path.join(tree, 'FFBArcadePlugin')
    src = read(os.path.join(p, 'DllMain.cpp')).splitlines()

    def block(start, end):
        s = next(i for i, l in enumerate(src) if re.search(start, l))
        e = next(i for i in range(s + 1, len(src)) if re.search(end, src[i]))
        return src[s:e + 1]
    out = ['// Generated by Tests/difftest.py from DllMain.cpp', '#include <Windows.h>', '#include <string>',
           '#include <vector>', '#include "SDL.h"', '#include "Core/GameFactory.h"', '#include "Core/ForceFeedback.h"',
           '#include "Core/Settings.h"', '#include "Core/GameIds.h"', '#include "Core/Config.h"']
    out += block(r'^void MEMwrite', r'^\}')
    out += block(r'^// global variables', r'^SDL_Event e;')
    if not any('ConstantInfHoldsAtZero' in l for l in out):
        out.append('bool ConstantInfHoldsAtZero = false;')
    out.append(RECORDERS)
    out.append('void HarnessConfig(std::vector<std::pair<const char*, int>>& values)\n{')
    out.append('\tconst ffb::Config& config = ffb::Config::Get();')
    for f in config_fields(os.path.join(p, 'Core', 'Config.h')):
        out.append(f'\tvalues.push_back({{ "{f}", (int)config.{f} }});')
    out.append('\tvalues.push_back({ "ConstantInfHoldsAtZero", (int)ConstantInfHoldsAtZero });')
    out.append('}')
    open(path, 'w', encoding='utf-8').write('\n'.join(out) + '\n')


def build(tree, arch, out):
    """Compiles the test program with the games of a plugin tree. Returns the path of harness.exe."""
    vcvars, sdl, redist = tool_paths()
    p = os.path.join(tree, 'FFBArcadePlugin')
    os.makedirs(out, exist_ok=True)
    support = os.path.join(out, 'support.cpp')
    write_support(tree, support)
    groups = {
        'games': glob.glob(os.path.join(p, 'GameFiles', '*.cpp')),
        'core': [f for f in glob.glob(os.path.join(p, 'Core', '*.cpp')) if not f.endswith('MemoryAccess.cpp')],
        'hardware': glob.glob(os.path.join(p, 'Hardware', '*.cpp')),
        'harness': [os.path.join(HARNESS, f) for f in ('main.cpp', 'mock.cpp', 'memory.cpp', 'mame.cpp')] + [support],
    }
    defs = ('/D WIN32 /D _WINDOWS /D _CRT_SECURE_NO_WARNINGS /D DIRECTINPUT_VERSION=0x0800 /D UNICODE /D _UNICODE '
            '/D NDEBUG /D HARNESS /D SDL_MAIN_HANDLED')
    flags = (f'/nologo /c /MP /std:c++17 /Od /Oy- /MT /EHsc /W0 /bigobj /FI"{HARNESS}\\force.h" /I"{HARNESS}" '
             f'/I"{p}" /I"{p}\\Core" /I"{sdl}\\include" {defs}')
    cmds = [f'call "{vcvars}" {arch} >nul']
    for name, files in groups.items():
        od = os.path.join(out, 'obj', name)
        shutil.rmtree(od, ignore_errors=True)
        os.makedirs(od)
        cmds.append(f'cl {flags} /Fo"{od}\\\\" ' + ' '.join(f'"{f}"' for f in files) + ' || exit /b 2')
    objs = ' '.join(f'"{os.path.join(out, "obj", g)}\\*.obj"' for g in groups)
    lib = os.path.join(sdl, 'lib', 'Win32' if arch == 'x86' else 'x64')
    # fixed base, below the addresses of the games, the same in every build
    cmds.append(f'link /nologo /OUT:"{out}\\harness.exe" /SUBSYSTEM:CONSOLE /BASE:0x60000000 /FIXED /DYNAMICBASE:NO {objs} '
                f'/LIBPATH:"{lib}" SDL2.lib user32.lib kernel32.lib advapi32.lib shell32.lib ole32.lib winmm.lib gdi32.lib '
                'ws2_32.lib xinput.lib dinput8.lib dxguid.lib || exit /b 3')
    script = os.path.join(out, 'build.cmd')
    open(script, 'w').write('@echo off\r\n' + '\r\n'.join(cmds) + '\r\n')
    env = dict(os.environ)
    env.pop('NoDefaultCurrentDirectoryInExePath', None)  # or cmd does not find vcvarsall's tools
    r = subprocess.run(['cmd.exe', '/c', script], capture_output=True, text=True, env=env, errors='replace')
    log = r.stdout + r.stderr
    open(os.path.join(out, 'build.log'), 'w', encoding='utf-8').write(log)
    if r.returncode != 0:
        for line in [l for l in log.splitlines() if ': error' in l or 'fatal error' in l][:30]:
            print('   ', line)
        sys.exit(f'Build failed ({arch}, {tree}), see {out}\\build.log')
    shutil.copy(os.path.join(redist, 'Win32' if arch == 'x86' else 'x64', 'SDL2.dll'), out)
    return os.path.join(out, 'harness.exe')

# ---------------------------------------------------------------------------------------------------
# Runs


class STARTUPINFO(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('lpReserved', wintypes.LPWSTR), ('lpDesktop', wintypes.LPWSTR), ('lpTitle', wintypes.LPWSTR),
                ('dwX', wintypes.DWORD), ('dwY', wintypes.DWORD), ('dwXSize', wintypes.DWORD), ('dwYSize', wintypes.DWORD),
                ('dwXCountChars', wintypes.DWORD), ('dwYCountChars', wintypes.DWORD), ('dwFillAttribute', wintypes.DWORD),
                ('dwFlags', wintypes.DWORD), ('wShowWindow', wintypes.WORD), ('cbReserved2', wintypes.WORD),
                ('lpReserved2', ctypes.c_void_p), ('hStdInput', wintypes.HANDLE), ('hStdOutput', wintypes.HANDLE), ('hStdError', wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [('hProcess', wintypes.HANDLE), ('hThread', wintypes.HANDLE), ('dwProcessId', wintypes.DWORD), ('dwThreadId', wintypes.DWORD)]


class MEMORY_BASIC_INFORMATION(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_void_p), ('AllocationBase', ctypes.c_void_p), ('AllocationProtect', wintypes.DWORD),
                ('PartitionId', wintypes.WORD), ('RegionSize', ctypes.c_size_t), ('State', wintypes.DWORD),
                ('Protect', wintypes.DWORD), ('Type', wintypes.DWORD)]


k32 = ctypes.WinDLL('kernel32', use_last_error=True)
k32.VirtualAllocEx.restype = ctypes.c_void_p
k32.VirtualAllocEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD, wintypes.DWORD]
k32.VirtualQueryEx.restype = ctypes.c_size_t
k32.VirtualQueryEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.POINTER(MEMORY_BASIC_INFORMATION), ctypes.c_size_t]


def reserve(process, start, end):
    """Reserves the free memory of a process between two addresses"""
    MEM_FREE, MEM_RESERVE, PAGE_NOACCESS = 0x10000, 0x2000, 0x01
    mbi = MEMORY_BASIC_INFORMATION()
    address = start
    while address < end:
        if not k32.VirtualQueryEx(process, address, ctypes.byref(mbi), ctypes.sizeof(mbi)):
            break
        region_end = (mbi.BaseAddress or 0) + mbi.RegionSize
        if mbi.State == MEM_FREE:
            low = (max(address, mbi.BaseAddress or 0) + 0xFFFF) & ~0xFFFF
            high = min(region_end, end) & ~0xFFFF
            if high > low:
                k32.VirtualAllocEx(process, low, high - low, MEM_RESERVE, PAGE_NOACCESS)
        address = region_end
k32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.BOOL, wintypes.DWORD,
                               ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(STARTUPINFO), ctypes.POINTER(PROCESS_INFORMATION)]


def launch(args, cwd, env, timeout):
    """Starts the test program suspended, reserves the low memory (where the games' addresses are) before
    the loader puts its heaps there, then runs it. Returns the exit code, or 'timeout'."""
    cmd = subprocess.list2cmdline(args)
    block = ''.join(f'{k}={v}\0' for k, v in env.items()) + '\0'
    envbuf = ctypes.create_unicode_buffer(block, len(block))
    si = STARTUPINFO()
    si.cb = ctypes.sizeof(si)
    pi = PROCESS_INFORMATION()
    CREATE_SUSPENDED, CREATE_UNICODE_ENVIRONMENT, CREATE_NO_WINDOW = 0x4, 0x400, 0x08000000
    if not k32.CreateProcessW(None, ctypes.create_unicode_buffer(cmd), None, None, False,
                              CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, envbuf, cwd,
                              ctypes.byref(si), ctypes.byref(pi)):
        raise OSError(ctypes.get_last_error())
    reserve(pi.hProcess, 0x00400000, 0x50000000)
    k32.ResumeThread(pi.hThread)
    r = k32.WaitForSingleObject(pi.hProcess, int(timeout * 1000))
    if r != 0:
        k32.TerminateProcess(pi.hProcess, 9)
        k32.WaitForSingleObject(pi.hProcess, 5000)
    code = wintypes.DWORD()
    k32.GetExitCodeProcess(pi.hProcess, ctypes.byref(code))
    k32.CloseHandle(pi.hThread)
    k32.CloseHandle(pi.hProcess)
    return 'timeout' if r != 0 else code.value


# Exit codes of a process that could not start: DLL initialization failed, commit limit, no memory
START_FAILURES = {0xC0000142, 0xC000012D, 0xC0000017}


def run_one(exe, traces, outputs, job):
    name, gid, rom, window, variant, seed, ticks = job
    d = tempfile.mkdtemp(prefix='ffbtest_')
    try:
        settings = dict(FIXED, **(INPUTS if variant == 'inputs' else {}))
        lines = ['[Settings]', f'GameId={gid}'] + [f'{k}={v}' for k, v in settings.items()]
        open(os.path.join(d, 'FFBPlugin.ini'), 'w').write('\r\n'.join(lines) + '\r\n')
        trace = os.path.join(traces, trace_name(job))
        part = trace + '.part'  # renamed once complete: an interrupted run is run again next time
        env = {k: v for k, v in os.environ.items() if not k.startswith('HARNESS_')}
        env['HARNESS_OUTPUTS'] = outputs
        if variant != 'default':
            env['HARNESS_HASHED'] = '1'
        if window:
            env['HARNESS_WINDOW'] = window
        args = [exe, part, str(gid), str(seed), str(ticks)] + ([rom.replace('\n', '\\n')] if rom is not None else [])
        for attempt in range(3):
            code = launch(args, d, env, 300)
            # the process did not start (machine short of memory or desktop heap): once more
            if code not in START_FAILURES or (os.path.exists(part) and os.path.getsize(part) > 0):
                break
            time.sleep(2)
        if code != 0:
            with open(part, 'a') as f:
                f.write(f'EXIT {code}\n')
        os.replace(part, trace)
        return name, code
    finally:
        shutil.rmtree(d, ignore_errors=True)


def run_all(exe, traces, outputs, jobs, workers, label):
    """Runs the jobs whose trace is not there yet"""
    os.makedirs(traces, exist_ok=True)
    todo = [j for j in jobs if not os.path.exists(os.path.join(traces, trace_name(j)))]
    if not todo:
        print(f'  {label}: {len(jobs)} runs already done')
        return
    start = time.time()
    with ThreadPoolExecutor(max_workers=workers) as pool:
        codes = list(pool.map(lambda j: run_one(exe, traces, outputs, j), todo))
    failed = sorted({(n, c) for n, c in codes if c != 0})
    print(f'  {label}: {len(todo)} runs in {time.time() - start:.0f} s, {len(failed)} games not ending with 0 '
          f'(the same in both versions is fine)')

# ---------------------------------------------------------------------------------------------------
# Comparison


def compare(base, new, jobs, report):
    """Compares the traces; writes the differences to the report. Returns the names of the runs that differ."""
    differ = []
    with open(report, 'a', encoding='utf-8') as out:
        for job in jobs:
            n = trace_name(job)
            a = open(os.path.join(base, n), errors='replace').read().splitlines()
            b = open(os.path.join(new, n), errors='replace').read().splitlines()
            if a == b:
                os.remove(os.path.join(new, n))  # keep only the traces that differ
                continue
            differ.append(n)
            out.write(f'=== {n}\n')
            for i, line in enumerate(difflib.unified_diff(a, b, 'base', 'new', n=1, lineterm='')):
                if i >= 60:
                    out.write('    ...\n')
                    break
                out.write(f'    {line}\n')
    return differ


def export(ref, dest):
    """The FFBArcadePlugin folder of a commit, extracted to dest"""
    data = subprocess.run(['git', '-C', REPO, 'archive', '--format=tar', ref, 'FFBArcadePlugin'], capture_output=True, check=True).stdout
    shutil.rmtree(dest, ignore_errors=True)
    os.makedirs(dest)
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(dest, filter='data')


def harness_hash(outputs):
    """What the traces of a base depend on besides its commit: the test program, this script, the outputs"""
    h = hashlib.sha1()
    for f in sorted(glob.glob(os.path.join(HARNESS, '*'))) + [os.path.abspath(__file__)]:
        h.update(open(f, 'rb').read())
    h.update(outputs.encode())
    return h.hexdigest()[:8]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--base', default='HEAD', help='commit compared to the working tree (default HEAD)')
    ap.add_argument('--arch', default='x86,x64', help='x86, x64 or both (default)')
    ap.add_argument('--filter', help='regular expression on the run names (g76_CRUISN_BLAST, rom22_vr...)')
    ap.add_argument('--quick', action='store_true', help='one seed, fewer settings variants')
    ap.add_argument('--outputs', choices=('all', 'plain'), default='all',
                    help='MAME output names: also with the mainpcb: prefix (all, default), or without it only (plain)')
    ap.add_argument('--jobs', type=int, default=3, help='runs in parallel (default 3)')
    ap.add_argument('--work', default=os.path.join(tempfile.gettempdir(), 'ffb-difftest'), help='work folder')
    args = ap.parse_args()
    sys.stdout.reconfigure(line_buffering=True)  # progress shown as it goes, also in a log file

    sha = subprocess.run(['git', '-C', REPO, 'rev-parse', '--verify', args.base + '^{commit}'], capture_output=True, text=True, check=True).stdout.strip()
    work = args.work
    os.makedirs(work, exist_ok=True)
    base_tree = os.path.join(work, f'tree-{sha[:10]}')
    if not os.path.exists(os.path.join(base_tree, 'FFBArcadePlugin', 'DllMain.cpp')):
        export(sha, base_tree)
    names = '\n'.join(output_names([base_tree, REPO], args.outputs == 'all')) + '\n'
    outputs = os.path.join(work, 'outputs.txt')
    open(outputs, 'w').write(names)
    # the builds and traces of the base are kept for the next comparison with the same base
    base_dir = os.path.join(work, f'base-{sha[:10]}-{harness_hash(names)}')
    for d in glob.glob(os.path.join(work, 'base-*')) + glob.glob(os.path.join(work, 'tree-*')):
        if d not in (base_dir, base_tree):
            shutil.rmtree(d, ignore_errors=True)
    new_dir = os.path.join(work, 'new')
    shutil.rmtree(new_dir, ignore_errors=True)

    jobs = jobs_of(REPO, args.quick)
    if args.filter:
        jobs = [j for j in jobs if re.search(args.filter, j[0])]
    report = os.path.join(work, 'report.txt')
    open(report, 'w', encoding='utf-8').write(f'Base {args.base} ({sha[:10]}) and the working tree\n')
    print(f'Base {args.base} ({sha[:10]}) and the working tree: {len(jobs)} runs per version and architecture')

    total = []
    for arch in [a.strip() for a in args.arch.split(',') if a.strip()]:
        print(f'{arch}:')
        base_bin = os.path.join(base_dir, arch)
        exe = os.path.join(base_bin, 'harness.exe')
        if not os.path.exists(exe):
            print('  building the base')
            exe = build(base_tree, arch, base_bin)
        print('  building the working tree')
        new_exe = build(REPO, arch, os.path.join(new_dir, arch))
        run_all(exe, os.path.join(base_bin, 'traces'), outputs, jobs, args.jobs, 'base')
        run_all(new_exe, os.path.join(new_dir, arch, 'traces'), outputs, jobs, args.jobs, 'working tree')
        with open(report, 'a', encoding='utf-8') as out:
            out.write(f'\n##### {arch}\n')
        differ = compare(os.path.join(base_bin, 'traces'), os.path.join(new_dir, arch, 'traces'), jobs, report)
        total += [f'{arch} {n}' for n in differ]
        games = sorted({n.split('.')[0] for n in differ})
        print(f'  {len(jobs) - len(differ)} identical, {len(differ)} different' + (f': {", ".join(games)}' if games else ''))

    if total:
        print(f'Differences in {report}; the traces that differ are in {new_dir}\\<arch>\\traces')
    else:
        print('All identical')
    sys.exit(1 if total else 0)


if __name__ == '__main__':
    main()
