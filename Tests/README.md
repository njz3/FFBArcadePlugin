# Differential test of the plugin

The force feedback can only be checked on the real hardware, game by game. This test checks on a PC
that a change of the plugin changes what it should, and nothing else: it compiles the games of two
versions of the plugin into a test program, runs every game in both, and compares what each one asks.

```
python Tests/difftest.py
```

compares the last commit (`HEAD`) with the working tree, changes not committed included, in 32 and 64 bits.

| Option | |
|---|---|
| `--base REF` | the commit to compare with (default `HEAD`); `--base v2.1.0`, `--base HEAD~3`... |
| `--arch x86` | one architecture only (default `x86,x64`) |
| `--filter REGEX` | only the runs whose name matches: `g76_` (Cruis'n Blast), `rom22_vr`, `rom22_harddriv` |
| `--quick` | one seed instead of two, fewer settings variants |
| `--outputs plain` | MAME outputs without the `mainpcb:` prefix only (see below) |
| `--jobs N` | runs in parallel (default 3) |
| `--work DIR` | the work folder (default `%TEMP%\ffb-difftest`) |

It prints, per architecture, the number of identical runs and the games that differ, and ends with
code 0 when everything is identical, 1 otherwise. The differences are in `report.txt` of the work
folder (the first 60 lines of the diff of each run), and the traces that differ in
`new\<arch>\traces`, next to those of the base in `base-<commit>-<hash>\<arch>\traces`. The base is
compiled and run once: the next comparisons with the same base only run the working tree (a full
comparison of both architectures takes about 10 minutes the first time).

Needs Visual Studio 2022 (C++) and Python 3.12 or later, and the SDL2 packages in
`FFBArcadePlugin\packages`, restored by the first build of the plugin.

## What is run

The jobs are read from the sources of the working tree:

- every game of `Core/GameFactory.cpp` (TeknoParrot and the others), 3000 loops of 16 ms;
- every rom of `GameFiles/EmulatorGames.cpp` (MAME, Supermodel, Flycast) and a rom the plugin does not
  know, 2500 loops, with random outputs: the names the boards of `Hardware/` compare with (`Is(name, {...})`),
  each also with the `mainpcb:` prefix of MAME (see below), and a name that no board reads;
- Demul and M2Emulator with the window of each of their games (and none), Road Fighters 3D, 1500 loops;

each with two FFBPlugin.ini, two seeds:

- `default`: the default value of every setting;
- `hashed`: a value for every setting, made from its name (0-2 for a switch, 1-120 for a strength);
- `inputs` (Demul, M2Emulator, Road Fighters 3D): `hashed` with the inputs of the wheel on.

In every variant the log, the start delay, the network outputs and the message boxes are off.

MAME names the outputs of a device by its tag: in MAME 0.289 the games whose board is a `mainpcb` device
(Hard Drivin', Race Drivin', the X Board and System 32 games) send `mainpcb:wheel`, `mainpcb:lamp1`... The
harness sends each name both ways, so that a board that reads only one of them shows. `--outputs plain`
sends only the short names, as the older MAME versions and the other emulators do.

## What is recorded

One line per call, with the loop number (`harness/mock.cpp`):

- `E`: an effect, with its strength and length, on the wheel or on device 2 or 3;
- `W`: a write to the memory of the game (address, size, value), `PatternScan`;
- `MH_...`: the hooks (MinHook is replaced, the hooks are recorded, not installed); in 32 bits, the
  detours are called with random arguments at each loop (`Detour`);
- `CreateThread`, `RunThread`: the threads of the game, run after the loops for 300 of their `Sleep`;
- `C`: the settings of `ffb::Config` (all of them at the start, then those that change);
- `O`: the outputs sent (roms); `MessageBox`, `keybd_event`, `SendInput`, `system`, `PostMessage`;
- `Fault` and `EXIT`: a crash of the game code, which ends the run (`EXIT 3` is an `ExitProcess` of the game).

## What is simulated

`harness/force.h` replaces, in every file compiled, the calls that would depend on the machine:
time (`Sleep` advances a virtual clock), threads, the windows of the emulators (`HARNESS_WINDOW`, from loop
30), keyboard, `GetModuleHandle` (the game module is at 0x10000000), `ReadProcessMemory`,
`VirtualProtect`, `LoadLibrary`, `rand`, SDL events (random joystick events at each loop), the TeknoParrot
shared memory (random values), the settings (`GetPrivateProfileInt`). The memory of the game is a function
of the address, the loop and the seed (values that change from time to time, command bytes 0x80-0x87,
floats in -1.5..1.5...), and returns what the plugin wrote. The test program is started suspended, the
memory 0x400000-0x50000000 reserved first, so that the raw accesses of some games to fixed addresses
land on pages committed by the fault handler, the same in every run.

Not covered: `DllMain.cpp` (the devices, the effects themselves, the FFB loop; the test starts at the
calls of the games), the network outputs (`MAMENetworkOutputs.cpp`), the GUI. A game only does what the
simulated memory makes it do: a branch that needs a precise value may never run.

## When the base is an older version

The harness compiles `Core/`, `Hardware/` and `GameFiles/` and generates `support.cpp` from `DllMain.cpp`
and `Core/Config.h`: the base must have the classes of `Core/` and `ffb::Config` (commit a71f024,
2026-11, or later). The refactor that brought them was checked the same way against the code before it,
with an adapter of the old interface, not kept (see REFACTOR.md).
