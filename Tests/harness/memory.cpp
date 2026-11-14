// The accesses of ffb::Memory to the game memory, given to the mocks (replaces Core/MemoryAccess.cpp)
#include "Core/Memory.h"
#include "mock.h"

namespace ffb
{
	void Memory::ReadBytes(INT_PTR address, void* destination, size_t size, bool floating)
	{
		HarnessReadTyped(address, destination, size, floating);
	}

	void Memory::WriteBytes(INT_PTR address, const void* source, size_t size)
	{
		HarnessWriteTyped(address, source, size);
	}

	char* Memory::FindPattern(const char* pattern, const char* mask, const char* skip)
	{
		return HarnessPatternScan(pattern, mask);
	}
}
