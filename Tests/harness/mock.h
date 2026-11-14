// Deterministic mocks of the test program: virtual time, game memory, threads, hooks, SDL events,
// windows of the emulated games, settings.
#pragma once
#include <Windows.h>
#include <stdint.h>
#include "SDL.h"

extern int g_tick;         // FFB loop iteration (16 ms each)
extern uint64_t g_seed;

// Trace of what the plugin asks: effects, memory writes, hooks, threads. One line per call.
void Trace(const char* format, ...);

// Virtual time in ms
DWORD HarnessNow();
void HarnessAdvance(DWORD ms);

// Memory of the game. Addresses are absolute: the game module base is HARNESS_MODULE_BASE.
#define HARNESS_MODULE_BASE ((INT_PTR)0x10000000)
void HarnessReadTyped(INT_PTR address, void* dest, size_t size, bool floating);
void HarnessWriteTyped(INT_PTR address, const void* src, size_t size);
BOOL HarnessReadProcessMemory(INT_PTR address, LPVOID dest, SIZE_T size, SIZE_T* read);
BOOL HarnessWriteProcessMemory(INT_PTR address, LPCVOID src, SIZE_T size, SIZE_T* written);
char* HarnessPatternScan(const char* pattern, const char* mask);

void WINAPI HarnessSleep(DWORD ms);
HANDLE HarnessCreateThread(LPTHREAD_START_ROUTINE routine, LPVOID parameter);
SDL_Thread* HarnessSDLCreateThread();
DWORD HarnessGetTickCount();
ULONGLONG HarnessGetTickCount64();
int HarnessMessageBox(const char* text);
BOOL HarnessVirtualProtect(LPVOID address, SIZE_T size, DWORD protect, PDWORD oldProtect);
int HarnessPollEvent(SDL_Event* event);
void HarnessExitProcess(UINT code);
BOOL HarnessTerminateProcess();
BOOL HarnessPostMessage();
void HarnessKeyEvent(BYTE key, DWORD flags);
UINT HarnessSendInput(UINT count);
SHORT HarnessGetAsyncKeyState(int key);
// The window of the emulated game: its title is in the HARNESS_WINDOW variable, it appears at tick 30
HWND HarnessFindWindowA(const char* title);
HWND HarnessFindWindowW(const wchar_t* title);
BOOL HarnessEnumWindows(WNDENUMPROC callback, LPARAM parameter);
int HarnessGetWindowTextW(HWND window, wchar_t* text, int size);
int HarnessGetWindowTextA(HWND window, char* text, int size);
int HarnessSystem(const char* command);
// Runs the threads the game created, one after the other, for 300 of their Sleep calls each
void HarnessRunThreads();
HMODULE HarnessLoadLibrary(const char* name);
int HarnessRand();
void HarnessSrand(unsigned int seed);
HMODULE HarnessGetModuleHandle(const void* name);
FARPROC HarnessGetProcAddress();

// Called by the harness before each FFB loop iteration: new events, new TeknoParrot values
void HarnessBeginTick(int joystick1, int joystick2);
void HarnessInstallFaultHandler();
// Named file mappings get a name of their own in each harness process (runs in parallel)
HANDLE HarnessCreateFileMapping(HANDLE file, LPSECURITY_ATTRIBUTES attributes, DWORD protect, DWORD high, DWORD low, LPCWSTR name);
HANDLE HarnessOpenFileMapping(DWORD access, BOOL inherit, LPCWSTR name);
// The integer settings: the value of FFBPlugin.ini when the key is there, else, when the HARNESS_HASHED
// variable is set, a value made from the name of the key, else the default value
UINT HarnessGetProfileInt(LPCWSTR section, LPCWSTR key, INT defaultValue, LPCWSTR file);
