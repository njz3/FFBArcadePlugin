#pragma once

// IDirectInputDevice8::Acquire can block for ever, holding the lock of its device, in two cases. DirectInput
// has a single worker thread per process, told of an acquired device through one shared variable and one
// shared event, without a lock:
// - two threads call Acquire at the same time: the answer to one of them is lost. At startup, the emulator
//   acquires its devices on its main thread while SDL opens the wheel on the plugin's one;
// - a thread acquires again a device it has just released, as SDL does when it opens a wheel, and the worker
//   thread gets a last read of the previous time: it waits for the lock of the device to queue its events.
//
// Makes Acquire and Unacquire take a lock common to the whole process, and refuses the event queues, without
// which the worker thread does not need the lock of the device. For the devices of the game and those of SDL,
// which calls the system dinput8.dll without going through this DLL. To call before any device is created,
// not from DllMain. Only the first call does something.
void SerializeDirectInputAcquire();
