// Forced include of every translation unit of the test program: the system calls that would make a
// run depend on time, threads, windows, files or the real process are replaced by deterministic
// mocks (mock.cpp, which undoes these macros).
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <mmsystem.h>
#include <atlbase.h>
#include <atlstr.h>
#include <stdint.h>
#include "SDL.h"
#include "mock.h"

#define Sleep(ms) HarnessSleep(ms)
#define CreateThread(a, b, c, d, e, f) HarnessCreateThread((LPTHREAD_START_ROUTINE)(c), (LPVOID)(d))
#define GetTickCount() HarnessGetTickCount()
#define GetTickCount64() HarnessGetTickCount64()
#define timeGetTime() HarnessGetTickCount()
#define MessageBoxA(a, b, c, d) HarnessMessageBox(b)
#define MessageBoxW(a, b, c, d) HarnessMessageBox("w")
#define MessageBeep(x) TRUE
#define VirtualProtect(a, b, c, d) HarnessVirtualProtect((LPVOID)(a), (SIZE_T)(b), (DWORD)(c), (PDWORD)(d))
#define SDL_WaitEvent(ev) HarnessPollEvent(ev)
#define SDL_PollEvent(ev) HarnessPollEvent(ev)
#define SDL_CreateThread(fn, name, data) HarnessSDLCreateThread()
#define ExitProcess(code) HarnessExitProcess(code)
#define TerminateProcess(p, code) HarnessTerminateProcess()
#define PostMessage(h, m, w, l) HarnessPostMessage()
#define PostMessageA(h, m, w, l) HarnessPostMessage()
#define PostMessageW(h, m, w, l) HarnessPostMessage()
#define SendMessage(h, m, w, l) ((LRESULT)0)
#define SendMessageA(h, m, w, l) ((LRESULT)0)
#define SendMessageW(h, m, w, l) ((LRESULT)0)
#define keybd_event(a, b, c, d) HarnessKeyEvent((a), (c))
#define SendInput(n, in, size) HarnessSendInput((n))
#define GetAsyncKeyState(k) HarnessGetAsyncKeyState(k)
#define GetKeyState(k) HarnessGetAsyncKeyState(k)
#define FindWindowA(c, n) HarnessFindWindowA(n)
#define FindWindowW(c, n) HarnessFindWindowW(n)
#define EnumWindows(cb, lp) HarnessEnumWindows((WNDENUMPROC)(cb), (LPARAM)(lp))
#define GetWindowTextW(h, b, n) HarnessGetWindowTextW((h), (b), (n))
#define GetWindowTextA(h, b, n) HarnessGetWindowTextA((h), (b), (n))
#define system(c) HarnessSystem(c)
#define LoadLibraryA(n) HarnessLoadLibrary(n)
#define LoadLibraryW(n) HarnessLoadLibrary("w")
#define rand() HarnessRand()
#define srand(s) HarnessSrand(s)
#define GetModuleHandleA(n) HarnessGetModuleHandle((const void*)(n))
#define GetModuleHandleW(n) HarnessGetModuleHandle((const void*)(n))
#define GetProcAddress(m, n) HarnessGetProcAddress()
#define ReadProcessMemory(p, a, b, n, r) HarnessReadProcessMemory((INT_PTR)(a), (b), (n), (r))
#define WriteProcessMemory(p, a, b, n, r) HarnessWriteProcessMemory((INT_PTR)(a), (b), (n), (r))
#define CreateFileMappingW(h, a, p, hi, lo, name) HarnessCreateFileMapping((h), (a), (p), (hi), (lo), (name))
#define OpenFileMappingW(access, inherit, name) HarnessOpenFileMapping((access), (inherit), (name))
#define GetPrivateProfileIntW(s, k, d, f) HarnessGetProfileInt((s), (k), (d), (f))
