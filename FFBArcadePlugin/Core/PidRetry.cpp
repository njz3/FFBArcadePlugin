#include <Windows.h>
#include "PidRetry.h"
#include "Log.h"

typedef BOOLEAN(WINAPI* SetFeatureFunction)(HANDLE device, PVOID report, ULONG length);
typedef BOOL(WINAPI* WriteFileFunction)(HANDLE file, LPCVOID buffer, DWORD length, LPDWORD written, LPOVERLAPPED overlapped);

static SetFeatureFunction originalSetFeature;
static WriteFileFunction originalWriteFile;

// True to send the report again. The next attempt is nearly always accepted; gives up after about 0.1 s.
static bool Refused(int attempt)
{
	DWORD error = GetLastError();
	if ((error != ERROR_NO_MORE_ITEMS && error != ERROR_OPERATION_ABORTED) || attempt >= 60)
		return false;
	Sleep(attempt < 10 ? 0 : 1);
	return true;
}

static BOOLEAN WINAPI SetFeatureAgain(HANDLE device, PVOID report, ULONG length)
{
	BOOLEAN sent;
	for (int attempt = 0; !(sent = originalSetFeature(device, report, length)) && Refused(attempt); attempt++);
	return sent;
}

static BOOL WINAPI WriteFileAgain(HANDLE file, LPCVOID buffer, DWORD length, LPDWORD written, LPOVERLAPPED overlapped)
{
	BOOL sent;
	for (int attempt = 0; !(sent = originalWriteFile(file, buffer, length, written, overlapped)) && Refused(attempt); attempt++);
	return sent;
}

// Replaces a function in the import table of a module, for the calls of this module only
template<class Function> static bool ReplaceImport(HMODULE module, const char* name, Function replacement, Function& original)
{
	BYTE* base = (BYTE*)module;
	IMAGE_NT_HEADERS* headers = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
	DWORD imports = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
	if (imports == 0)
		return false;

	for (IMAGE_IMPORT_DESCRIPTOR* library = (IMAGE_IMPORT_DESCRIPTOR*)(base + imports); library->Name != 0; library++)
	{
		if (library->OriginalFirstThunk == 0)
			continue;
		IMAGE_THUNK_DATA* names = (IMAGE_THUNK_DATA*)(base + library->OriginalFirstThunk);
		IMAGE_THUNK_DATA* functions = (IMAGE_THUNK_DATA*)(base + library->FirstThunk);
		for (; names->u1.AddressOfData != 0; names++, functions++)
		{
			if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) || strcmp(((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, name) != 0)
				continue;
			DWORD protection;
			if (!VirtualProtect(functions, sizeof(*functions), PAGE_READWRITE, &protection))
				return false;
			original = (Function)functions->u1.Function; // before the replacement, which calls it
			InterlockedExchangePointer((PVOID*)&functions->u1.Function, (PVOID)replacement);
			VirtualProtect(functions, sizeof(*functions), protection, &protection);
			return true;
		}
	}
	return false;
}

static BOOL CALLBACK Install(PINIT_ONCE, PVOID, PVOID*)
{
	// Never freed, so that DirectInput gets this copy
	char path[MAX_PATH];
	GetSystemDirectoryA(path, MAX_PATH);
	strcat_s(path, "\\pid.dll");
	HMODULE pid = LoadLibraryA(path);

	bool feature = pid && ReplaceImport<SetFeatureFunction>(pid, "HidD_SetFeature", &SetFeatureAgain, originalSetFeature);
	bool write = pid && ReplaceImport<WriteFileFunction>(pid, "WriteFile", &WriteFileAgain, originalWriteFile);
	ffb::Log::Write(feature && write ? "Refused PID reports sent again" : "Refused PID reports not sent again");
	return TRUE;
}

void RetryRefusedPidReports()
{
	static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
	InitOnceExecuteOnce(&once, Install, NULL, NULL);
}
