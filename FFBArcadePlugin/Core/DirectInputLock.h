#pragma once

// Two threads calling IDirectInputDevice8::Acquire at the same time can block for ever: DirectInput
// has a single worker thread per process, told of an acquired device through one shared variable and
// one shared event, without a lock. The acknowledgement of one of the threads is lost, or the worker
// waits for the device lock that this thread holds. At startup, the emulator acquires its devices on
// its main thread while SDL opens the wheel on the plugin's one.
//
// Makes Acquire and Unacquire take a lock common to the whole process, for the devices of the game
// and those of SDL, which calls the system dinput8.dll without going through this DLL. To call before
// any device is acquired, not from DllMain. Only the first call does something.
void SerializeDirectInputAcquire();
