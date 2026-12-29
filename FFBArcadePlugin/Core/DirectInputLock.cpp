#include <Windows.h>
#include <dinput.h>
#include "DirectInputLock.h"
#include "Log.h"

typedef HRESULT(STDMETHODCALLTYPE* DeviceMethod)(void* device);
typedef HRESULT(STDMETHODCALLTYPE* SetPropertyMethod)(void* device, REFGUID property, LPCDIPROPHEADER value);
typedef HRESULT(WINAPI* DirectInput8CreateFunction)(HINSTANCE hinst, DWORD dwVersion, REFIID riidltf, LPVOID* ppvOut, LPUNKNOWN punkOuter);

// Positions in the virtual table of IDirectInputDevice8A and IDirectInputDevice8W
static const int SetPropertySlot = 6;
static const int AcquireSlot = 7;
static const int UnacquireSlot = 8;

// Recursive, and never left locked for the others at exit: Windows ends a process that waits, while it
// exits, for a critical section whose owner has been killed
static CRITICAL_SECTION acquireLock;

enum { Ansi, Unicode, Interfaces };
static SetPropertyMethod originalSetProperty[Interfaces];
static DeviceMethod originalAcquire[Interfaces];
static DeviceMethod originalUnacquire[Interfaces];

static HRESULT CallLocked(DeviceMethod method, void* device)
{
	EnterCriticalSection(&acquireLock);
	HRESULT result = method(device);
	LeaveCriticalSection(&acquireLock);
	return result;
}

template<int Interface> static HRESULT STDMETHODCALLTYPE LockedAcquire(void* device)
{
	return CallLocked(originalAcquire[Interface], device);
}

template<int Interface> static HRESULT STDMETHODCALLTYPE LockedUnacquire(void* device)
{
	return CallLocked(originalUnacquire[Interface], device);
}

// No event queue: the caller reads the state of the device instead, as SDL does with this answer
template<int Interface> static HRESULT STDMETHODCALLTYPE SetPropertyWithoutQueue(void* device, REFGUID property, LPCDIPROPHEADER value)
{
	if (&property == &DIPROP_BUFFERSIZE)
		return DI_POLLEDDEVICE;
	return originalSetProperty[Interface](device, property, value);
}

template<class Method> static bool ReplaceMethod(void** table, int slot, Method replacement, Method& original)
{
	DWORD protection;
	if (!VirtualProtect(&table[slot], sizeof(void*), PAGE_READWRITE, &protection))
		return false;
	original = (Method)table[slot]; // before the replacement, which calls it
	InterlockedExchangePointer(&table[slot], (void*)replacement);
	VirtualProtect(&table[slot], sizeof(void*), protection, &protection);
	return true;
}

// All the devices of an interface share the virtual table of the system keyboard, which always exists
template<int Interface, class DirectInput, class Device>
static bool LockInterface(DirectInput8CreateFunction create, REFIID interfaceId)
{
	DirectInput* directInput = NULL;
	if (FAILED(create(GetModuleHandle(NULL), 0x0800, interfaceId, (LPVOID*)&directInput, NULL)) || directInput == NULL)
		return false;

	bool replaced = false;
	Device* device = NULL;
	if (SUCCEEDED(directInput->CreateDevice(GUID_SysKeyboard, &device, NULL)) && device != NULL)
	{
		void** table = *(void***)device;
		// the same table for both interfaces: already done
		replaced = table[AcquireSlot] == (void*)&LockedAcquire<Ansi>
			|| (ReplaceMethod<SetPropertyMethod>(table, SetPropertySlot, &SetPropertyWithoutQueue<Interface>, originalSetProperty[Interface])
				&& ReplaceMethod<DeviceMethod>(table, AcquireSlot, &LockedAcquire<Interface>, originalAcquire[Interface])
				&& ReplaceMethod<DeviceMethod>(table, UnacquireSlot, &LockedUnacquire<Interface>, originalUnacquire[Interface]));
		device->Release();
	}
	directInput->Release();
	return replaced;
}

static BOOL CALLBACK Install(PINIT_ONCE, PVOID, PVOID*)
{
	InitializeCriticalSection(&acquireLock);

	// The system library, which SDL uses, whatever the name of this DLL and the ChainLoad setting
	char path[MAX_PATH];
	GetSystemDirectoryA(path, MAX_PATH);
	strcat_s(path, "\\dinput8.dll");
	HMODULE library = LoadLibraryA(path);
	DirectInput8CreateFunction create = library ? (DirectInput8CreateFunction)GetProcAddress(library, "DirectInput8Create") : NULL;

	bool ansi = create && LockInterface<Ansi, IDirectInput8A, IDirectInputDevice8A>(create, IID_IDirectInput8A);
	bool unicode = create && LockInterface<Unicode, IDirectInput8W, IDirectInputDevice8W>(create, IID_IDirectInput8W);
	ffb::Log::Write(ansi && unicode ? "DirectInput Acquire serialized" : "DirectInput Acquire not serialized");
	return TRUE;
}

void SerializeDirectInputAcquire()
{
	static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
	InitOnceExecuteOnce(&once, Install, NULL, NULL);
}
