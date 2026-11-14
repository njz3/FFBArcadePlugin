// Deterministic mocks of the test program (see mock.h). Compiled with force.h, whose macros are undone here.
#undef Sleep
#undef CreateThread
#undef GetTickCount
#undef GetTickCount64
#undef VirtualProtect
#undef SDL_WaitEvent
#undef SDL_PollEvent
#undef ReadProcessMemory
#undef WriteProcessMemory
#undef GetModuleHandleA
#undef GetModuleHandleW
#undef GetProcAddress
#undef rand
#undef srand
#undef LoadLibraryA
#undef LoadLibraryW
#undef MessageBoxA
#undef MessageBoxW
#undef ExitProcess
#undef TerminateProcess
#undef CreateFileMappingW
#undef FindWindowA
#undef FindWindowW
#undef EnumWindows
#undef GetWindowTextW
#undef GetWindowTextA
#undef system
#undef OpenFileMappingW
#undef GetPrivateProfileIntW
#include "mock.h"
#include <map>
#include <string>
#include <vector>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>

int g_tick = 0;
uint64_t g_seed = 1;
static DWORD g_now = 100000; // ms
static FILE* g_trace = NULL;
static std::map<INT_PTR, uint8_t> g_written; // bytes written by the plugin, read back as such

static uint64_t Mix(uint64_t x)
{
	x += 0x9E3779B97F4A7C15ull;
	x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
	x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
	return x ^ (x >> 31);
}

void HarnessOpenTrace(const char* path)
{
	g_trace = fopen(path, "w");
}

void HarnessCloseTrace()
{
	if (g_trace)
		fclose(g_trace);
	g_trace = NULL;
}

void Trace(const char* format, ...)
{
	if (!g_trace)
		return;
	char text[2048];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	fprintf(g_trace, "%d %s\n", g_tick, text);
}

DWORD HarnessNow() { return g_now; }
void HarnessAdvance(DWORD ms) { g_now += ms; }

// A value of the game memory: changes every `period` ticks, period depending on the address
static uint64_t MemoryHash(INT_PTR address)
{
	uint64_t period = 1 + Mix(g_seed * 31 + (uint64_t)address) % 12;
	uint64_t epoch = (uint64_t)g_tick / period;
	return Mix(g_seed ^ ((uint64_t)address * 0x100000001B3ull) ^ (epoch * 0x9E3779B97F4A7C15ull));
}

static bool Written(INT_PTR address, size_t size)
{
	for (size_t i = 0; i < size; i++)
		if (g_written.find(address + (INT_PTR)i) == g_written.end())
			return false;
	return true;
}

static bool g_traceReads = getenv("HARNESS_READS") != NULL;

void HarnessReadTyped(INT_PTR address, void* dest, size_t size, bool floating)
{
	if (g_traceReads)
		Trace("R %llX %u%s", (unsigned long long)address, (unsigned)size, floating ? " f" : "");
	if (Written(address, size))
	{
		for (size_t i = 0; i < size; i++)
			((uint8_t*)dest)[i] = g_written[address + (INT_PTR)i];
		return;
	}

	uint64_t h = MemoryHash(address);
	unsigned pick = (unsigned)(h % 10);
	uint64_t r = h >> 8;

	if (floating)
	{
		double v;
		if (pick < 2) v = 0.0;
		else if (pick < 8) v = ((double)(r % 30001) / 10000.0) - 1.5;  // -1.5 .. 1.5
		else if (pick < 9) v = ((double)(r % 40001) / 100.0) - 200.0;  // -200 .. 200
		else v = (double)(r % 11);
		if (size == sizeof(float)) { float f = (float)v; memcpy(dest, &f, sizeof(f)); }
		else if (size == sizeof(double)) memcpy(dest, &v, sizeof(v));
		else memset(dest, 0, size);
		return;
	}

	// a byte of a command: 0, 1, a command code (0x80-0x87), or anything
	auto commandByte = [](uint64_t x) -> uint64_t {
		unsigned k = (unsigned)(x % 10);
		x >>= 4;
		return k < 2 ? 0 : k < 3 ? 1 + (x % 2) : k < 7 ? 0x80 + (x % 7) : (x & 0xFF);
	};
	uint64_t v;
	switch (size)
	{
	case 1:
		v = commandByte(h >> 4);
		break;
	case 2:
		v = pick < 3 ? 0 : pick < 6 ? (r & 0xFF) : pick < 8 ? (commandByte(r) | (commandByte(r >> 12) << 8)) : (r & 0xFFFF);
		break;
	default:
		if (pick < 2) v = 0;
		else if (pick < 3) v = r % 9;
		else if (pick < 4) v = r & 0xFF;
		else if (pick < 5) v = r & 0xFFFF;
		else if (pick < 9) v = commandByte(r) | (commandByte(r >> 12) << 8) | (commandByte(r >> 24) << 16) | (commandByte(r >> 36) << 24);
		else v = 0x20000000 + (r % 0x100000) * 16;
		break;
	}
	memset(dest, 0, size);
	memcpy(dest, &v, size < 8 ? size : 8);
}

void HarnessWriteTyped(INT_PTR address, const void* src, size_t size)
{
	std::string hex;
	char b[4];
	for (size_t i = 0; i < size; i++)
	{
		g_written[address + (INT_PTR)i] = ((const uint8_t*)src)[i];
		sprintf_s(b, "%02X", ((const uint8_t*)src)[size - 1 - i]);
		hex += b;
	}
	Trace("W %llX %u %s", (unsigned long long)address, (unsigned)size, hex.c_str());
}

BOOL HarnessReadProcessMemory(INT_PTR address, LPVOID dest, SIZE_T size, SIZE_T* read)
{
	HarnessReadTyped(address, dest, size, false);
	if (read) *read = size;
	return TRUE;
}

BOOL HarnessWriteProcessMemory(INT_PTR address, LPCVOID src, SIZE_T size, SIZE_T* written)
{
	HarnessWriteTyped(address, src, size);
	if (written) *written = size;
	return TRUE;
}

char* HarnessPatternScan(const char* pattern, const char* mask)
{
	uint64_t h = 0;
	for (const char* m = mask; *m; m++)
		h = Mix(h ^ (uint8_t)pattern[m - mask]);
	INT_PTR address = 0x30000000 + (INT_PTR)(h % 0x100000) * 16;
	Trace("PatternScan %s -> %llX", mask, (unsigned long long)address);
	return (char*)address;
}

static std::vector<std::pair<LPTHREAD_START_ROUTINE, LPVOID>> g_threads;
static __declspec(thread) bool g_inThread = false;
static __declspec(thread) int g_threadSleeps = 0;
static int g_lastJoystick1 = 0, g_lastJoystick2 = -1;

void WINAPI HarnessSleep(DWORD ms)
{
	g_now += ms;
	if (g_inThread)
	{
		g_tick++;
		HarnessBeginTick(g_lastJoystick1, g_lastJoystick2);
		if (++g_threadSleeps >= 300)
			ExitThread(0);
	}
}

HANDLE HarnessCreateThread(LPTHREAD_START_ROUTINE routine, LPVOID parameter)
{
	Trace("CreateThread");
	g_threads.push_back({ routine, parameter });
	return NULL;
}

static DWORD WINAPI ThreadWrapper(LPVOID index)
{
	g_inThread = true;
	g_threadSleeps = 0;
	auto& t = g_threads[(size_t)index];
	t.first(t.second);
	return 0;
}

void HarnessRunThreads()
{
	for (size_t i = 0; i < g_threads.size(); i++)
	{
		Trace("RunThread %u", (unsigned)i);
		HANDLE h = ::CreateThread(NULL, 0, ThreadWrapper, (LPVOID)i, 0, NULL);
		if (WaitForSingleObject(h, 20000) != WAIT_OBJECT_0)
		{
			Trace("ThreadTimeout");
			TerminateThread(h, 1);
		}
		CloseHandle(h);
	}
}

static const char* WindowTitle()
{
	static const char* title = getenv("HARNESS_WINDOW");
	return (title && g_tick >= 30) ? title : NULL;
}

static const HWND FakeWindow = (HWND)0x4321;

HWND HarnessFindWindowA(const char* title)
{
	const char* w = WindowTitle();
	return (w && title && strcmp(title, w) == 0) ? FakeWindow : NULL;
}

HWND HarnessFindWindowW(const wchar_t* title)
{
	const char* w = WindowTitle();
	if (!w || !title)
		return NULL;
	wchar_t wide[512];
	MultiByteToWideChar(CP_ACP, 0, w, -1, wide, 512);
	return wcscmp(title, wide) == 0 ? FakeWindow : NULL;
}

BOOL HarnessEnumWindows(WNDENUMPROC callback, LPARAM parameter)
{
	if (!WindowTitle())
		return TRUE;
	return callback(FakeWindow, parameter);
}

int HarnessGetWindowTextW(HWND window, wchar_t* text, int size)
{
	const char* w = WindowTitle();
	if (window != FakeWindow || !w || size <= 0)
		return 0;
	return MultiByteToWideChar(CP_ACP, 0, w, -1, text, size) - 1;
}

int HarnessGetWindowTextA(HWND window, char* text, int size)
{
	const char* w = WindowTitle();
	if (window != FakeWindow || !w || size <= 0)
		return 0;
	strncpy_s(text, size, w, _TRUNCATE);
	return (int)strlen(text);
}

int HarnessSystem(const char* command)
{
	Trace("system %s", command);
	return 0;
}

SDL_Thread* HarnessSDLCreateThread()
{
	Trace("SDL_CreateThread");
	return NULL;
}

DWORD HarnessGetTickCount() { return g_now; }
ULONGLONG HarnessGetTickCount64() { return g_now; }

int HarnessMessageBox(const char* text)
{
	Trace("MessageBox");
	return IDOK;
}

BOOL HarnessVirtualProtect(LPVOID address, SIZE_T size, DWORD protect, PDWORD oldProtect)
{
	if (oldProtect) *oldProtect = PAGE_EXECUTE_READWRITE;
	return TRUE;
}

// Events of the tick: a few random joystick events, then 0 (SDL_WaitEvent loops end)
static std::vector<SDL_Event> g_events;
static size_t g_nextEvent = 0;

void HarnessBeginTick(int joystick1, int joystick2)
{
	g_lastJoystick1 = joystick1;
	g_lastJoystick2 = joystick2;
	g_events.clear();
	g_nextEvent = 0;
	uint64_t h = Mix(g_seed * 7919 + (uint64_t)g_tick);
	int count = (int)(h % 4);
	for (int i = 0; i < count; i++)
	{
		uint64_t r = Mix(h + i * 104729);
		SDL_Event ev;
		memset(&ev, 0, sizeof(ev));
		int which = (r & 1) ? joystick1 : joystick2;
		switch ((r >> 1) % 5)
		{
		case 0:
		case 1:
			ev.type = SDL_JOYAXISMOTION;
			ev.jaxis.which = which;
			ev.jaxis.axis = (Uint8)((r >> 4) % 6);
			ev.jaxis.value = (Sint16)((r >> 8) & 0xFFFF);
			break;
		case 2:
			ev.type = SDL_JOYBUTTONDOWN;
			ev.jbutton.which = which;
			ev.jbutton.button = (Uint8)((r >> 4) % 24);
			ev.jbutton.state = SDL_PRESSED;
			break;
		case 3:
			ev.type = SDL_JOYBUTTONUP;
			ev.jbutton.which = which;
			ev.jbutton.button = (Uint8)((r >> 4) % 24);
			ev.jbutton.state = SDL_RELEASED;
			break;
		case 4:
			ev.type = SDL_JOYHATMOTION;
			ev.jhat.which = which;
			ev.jhat.hat = 0;
			static const Uint8 hats[] = { 0, 1, 2, 4, 8, 3, 6, 9, 12 };
			ev.jhat.value = hats[(r >> 4) % 9];
			break;
		}
		g_events.push_back(ev);
	}

	// TeknoParrot JvsState shared memory: new FFB values
	static HANDLE section = NULL;
	static int* jvs = NULL;
	if (!section)
	{
		section = HarnessCreateFileMapping(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 64, L"TeknoParrot_JvsState");
		if (section)
			jvs = (int*)MapViewOfFile(section, FILE_MAP_ALL_ACCESS, 0, 0, 64);
	}
	if (jvs)
	{
		for (int slot = 0; slot < 16; slot++)
		{
			uint64_t r = Mix(g_seed * 131 + slot * 7 + (uint64_t)(g_tick / (1 + slot % 5)));
			unsigned pick = (unsigned)(r % 10);
			jvs[slot] = pick < 2 ? 0 : pick < 7 ? (int)((r >> 8) % 0x100) : (int)((r >> 8) & 0xFFFFFF);
		}
	}
}

int HarnessPollEvent(SDL_Event* event)
{
	if (g_nextEvent >= g_events.size())
		return 0;
	if (event)
		*event = g_events[g_nextEvent];
	g_nextEvent++;
	return 1;
}

void HarnessExitProcess(UINT code)
{
	Trace("ExitProcess %u", code);
	HarnessCloseTrace();
	::ExitProcess(3);
}

BOOL HarnessTerminateProcess()
{
	Trace("TerminateProcess");
	return TRUE;
}

BOOL HarnessPostMessage()
{
	Trace("PostMessage");
	return TRUE;
}

void HarnessKeyEvent(BYTE key, DWORD flags)
{
	Trace("keybd_event %u %u", key, flags);
}

UINT HarnessSendInput(UINT count)
{
	Trace("SendInput %u", count);
	return count;
}

SHORT HarnessGetAsyncKeyState(int key)
{
	uint64_t r = Mix(g_seed * 3 + (uint64_t)key * 977 + (uint64_t)(g_tick / 5));
	return (r % 20) == 0 ? (SHORT)0x8000 : 0;
}

HMODULE HarnessLoadLibrary(const char* name)
{
	Trace("LoadLibrary");
	return NULL;
}

static uint64_t g_rand = 1;
int HarnessRand()
{
	g_rand = g_rand * 6364136223846793005ull + 1442695040888963407ull;
	return (int)((g_rand >> 33) & 0x7FFF);
}

void HarnessSrand(unsigned int seed)
{
	g_rand = seed;
}

HMODULE HarnessGetModuleHandle(const void* name)
{
	return name == NULL ? (HMODULE)HARNESS_MODULE_BASE : NULL;
}

FARPROC HarnessGetProcAddress()
{
	return NULL;
}

#ifndef _WIN64
static bool g_inDetour = false;
static DWORD g_savedEsp;
static DWORD g_savedEbp;
static DWORD g_recover;
#endif

// Raw accesses of the plugin to game addresses (hook patches...): the page is committed on the fly,
// not executable. A fault in a detour called by the harness ends that call.
static LONG CALLBACK FaultHandler(PEXCEPTION_POINTERS info)
{
	if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
		return EXCEPTION_CONTINUE_SEARCH;
	ULONG_PTR kind = info->ExceptionRecord->ExceptionInformation[0];
	void* address = (void*)info->ExceptionRecord->ExceptionInformation[1];
	if (kind != 8)
	{
		// the launcher reserved the low memory: the page only needs to be committed
		MEMORY_BASIC_INFORMATION mbi;
		if (VirtualQuery(address, &mbi, sizeof(mbi)) && mbi.State == MEM_RESERVE &&
			VirtualAlloc((void*)((INT_PTR)address & ~(INT_PTR)0xFFF), 0x1000, MEM_COMMIT, PAGE_READWRITE))
			return EXCEPTION_CONTINUE_EXECUTION;
		if (VirtualAlloc((void*)((INT_PTR)address & ~(INT_PTR)0xFFFF), 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))
			return EXCEPTION_CONTINUE_EXECUTION;
	}
#ifndef _WIN64
	if (g_inDetour)
	{
		Trace("DetourFault");
		info->ContextRecord->Esp = g_savedEsp;
		info->ContextRecord->Ebp = g_savedEbp;
		info->ContextRecord->Eip = g_recover;
		info->ContextRecord->Eax = 0;
		return EXCEPTION_CONTINUE_EXECUTION;
	}
#endif
	Trace("Fault %d %p", (int)kind, address);
	HarnessCloseTrace();
	::ExitProcess(4);
	return EXCEPTION_CONTINUE_SEARCH;
}

void HarnessInstallFaultHandler()
{
	AddVectoredExceptionHandler(1, FaultHandler);
}

// MinHook: hooks are recorded, never installed
extern "C" {
#include "MinHook.h"
}

static int OriginalStub() { return 0; }
std::vector<std::pair<LPVOID, LPVOID>> g_hooks; // target, detour

MH_STATUS WINAPI MH_Initialize(VOID) { Trace("MH_Initialize"); return MH_OK; }
MH_STATUS WINAPI MH_Uninitialize(VOID) { return MH_OK; }
MH_STATUS WINAPI MH_CreateHook(LPVOID pTarget, LPVOID pDetour, LPVOID* ppOriginal)
{
	Trace("MH_CreateHook %llX", (unsigned long long)(INT_PTR)pTarget);
	g_hooks.push_back({ pTarget, pDetour });
	if (ppOriginal) *ppOriginal = (LPVOID)&OriginalStub;
	return MH_OK;
}
MH_STATUS WINAPI MH_CreateHookApi(LPCWSTR pszModule, LPCSTR pszProcName, LPVOID pDetour, LPVOID* ppOriginal)
{
	Trace("MH_CreateHookApi %S %s", pszModule, pszProcName);
	if (ppOriginal) *ppOriginal = (LPVOID)&OriginalStub;
	return MH_OK;
}
MH_STATUS WINAPI MH_CreateHookApiEx(LPCWSTR pszModule, LPCSTR pszProcName, LPVOID pDetour, LPVOID* ppOriginal, LPVOID* ppTarget)
{
	Trace("MH_CreateHookApiEx %S %s", pszModule, pszProcName);
	if (ppOriginal) *ppOriginal = (LPVOID)&OriginalStub;
	if (ppTarget) *ppTarget = NULL;
	return MH_OK;
}
MH_STATUS WINAPI MH_RemoveHook(LPVOID pTarget) { return MH_OK; }
MH_STATUS WINAPI MH_EnableHook(LPVOID pTarget) { Trace("MH_EnableHook %llX", (unsigned long long)(INT_PTR)pTarget); return MH_OK; }
MH_STATUS WINAPI MH_DisableHook(LPVOID pTarget) { return MH_OK; }
MH_STATUS WINAPI MH_QueueEnableHook(LPVOID pTarget) { return MH_OK; }
MH_STATUS WINAPI MH_QueueDisableHook(LPVOID pTarget) { return MH_OK; }
MH_STATUS WINAPI MH_ApplyQueued(VOID) { return MH_OK; }
const char* WINAPI MH_StatusToString(MH_STATUS status) { return "MH"; }

// Calls the detours of the hooks with random arguments (x86 only): ecx/edx point to a scratch block
#ifndef _WIN64
// at the same address in every build: its address may end up in an effect. The launcher of difftest.py
// has reserved the low memory: the block is then only committed.
static uint8_t* Scratch()
{
	void* const address = (void*)0x0F000000;
	void* block = VirtualAlloc(address, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	return (uint8_t*)(block ? block : VirtualAlloc(address, 0x10000, MEM_COMMIT, PAGE_READWRITE));
}
static uint8_t* const g_scratch = Scratch();

static int CallWithArgs(LPVOID fn, const DWORD* args, int count)
{
	int result = 0;
	DWORD scratch = (DWORD)(g_scratch + 0x8000);
	g_inDetour = true;
	__asm {
		mov g_savedEsp, esp
		mov g_savedEbp, ebp
		lea eax, recover
		mov g_recover, eax
		mov ecx, count
		mov edx, args
	push_loop:
		test ecx, ecx
		jz do_call
		dec ecx
		push dword ptr[edx + ecx * 4]
		jmp push_loop
	do_call:
		mov ecx, scratch
		mov edx, scratch
		call fn
	recover:
		mov esp, g_savedEsp
		mov ebp, g_savedEbp
		mov result, eax
	}
	g_inDetour = false;
	return result;
}

static DWORD RandomArg(uint64_t r)
{
	switch (r % 6)
	{
	case 0: return 0;
	case 1: return (DWORD)((r >> 8) % 9);
	case 2: return (DWORD)((r >> 8) & 0xFF);
	case 3: { float f = (float)(((double)((r >> 8) % 30001) / 10000.0) - 1.5); DWORD d; memcpy(&d, &f, 4); return d; }
	case 4: return (DWORD)(g_scratch + 0x100 + ((r >> 8) % 0x7000));
	default: { float f = (float)((r >> 8) % 3); DWORD d; memcpy(&d, &f, 4); return d; }
	}
}

void HarnessCallDetours()
{
	for (size_t i = 0; i < g_hooks.size(); i++)
	{
		DWORD args[8];
		for (int a = 0; a < 8; a++)
			args[a] = RandomArg(Mix(g_seed * 17 + (uint64_t)g_tick * 8 + a + i * 1000));
		memset(g_scratch, 0, 0x10000);
		Trace("Detour %u", (unsigned)i);
		CallWithArgs(g_hooks[i].second, args, 8);
	}
}
#else
void HarnessCallDetours()
{
}
#endif

static std::wstring ProcessName(LPCWSTR name)
{
	return std::wstring(name) + L"_harness" + std::to_wstring(GetCurrentProcessId());
}

HANDLE HarnessCreateFileMapping(HANDLE file, LPSECURITY_ATTRIBUTES attributes, DWORD protect, DWORD high, DWORD low, LPCWSTR name)
{
	return CreateFileMappingW(file, attributes, protect, high, low, name ? ProcessName(name).c_str() : NULL);
}

HANDLE HarnessOpenFileMapping(DWORD access, BOOL inherit, LPCWSTR name)
{
	return OpenFileMappingW(access, inherit, ProcessName(name).c_str());
}

static uint32_t Crc32(const char* text)
{
	uint32_t crc = 0xFFFFFFFF;
	for (; *text; text++)
	{
		crc ^= (uint8_t)*text;
		for (int bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
	}
	return ~crc;
}

// A value for a setting that is not in FFBPlugin.ini: 0 to 2 for a switch, 1 to 120 for a strength
// or a length, 0 to 9 otherwise
static int HashedValue(const std::string& key)
{
	static const char* const switches[] = { "Enable", "Use", "Reverse", "Double", "PowerMode", "AlternativeFFB",
		"InputDevice", "Show", "Ignore", "Auto", "Single", "FFBOr", "HowtoRumble", "Swap", "Invert", "Disable" };
	static const char* const amounts[] = { "Strength", "Force", "Length", "Period", "Divide", "Gain", "Motor",
		"Centering", "Friction", "Deadzone", "Delay" };
	uint32_t h = Crc32(key.c_str());
	for (const char* s : switches)
		if (key.compare(0, strlen(s), s) == 0)
			return (int)(h % 3);
	for (const char* a : amounts)
		if (key.find(a) != std::string::npos)
			return (int)(1 + h % 120);
	return (int)(h % 10);
}

UINT HarnessGetProfileInt(LPCWSTR section, LPCWSTR key, INT defaultValue, LPCWSTR file)
{
	wchar_t probe[64];
	GetPrivateProfileStringW(section, key, L"\x01", probe, 64, file);
	if (!(probe[0] == 1 && probe[1] == 0))
		return GetPrivateProfileIntW(section, key, defaultValue, file);
	static const bool hashed = getenv("HARNESS_HASHED") != NULL;
	if (hashed && section && key && _wcsicmp(section, L"Settings") == 0)
	{
		char name[256];
		WideCharToMultiByte(CP_ACP, 0, key, -1, name, sizeof(name), NULL, NULL);
		return (UINT)HashedValue(name);
	}
	return (UINT)defaultValue;
}
