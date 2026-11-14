// The outputs of MAME, Supermodel and Flycast, given to the plugin as MAME64.dll does
// (GameFiles/MAMEOutputs.cpp)
#include <Windows.h>
int __stdcall mame_copydata(int id, const char* name);
int __stdcall mame_updatestate(const char* id, int state);
void HarnessMameGame(const char* name) { mame_copydata(0, name); }
void HarnessMameOutput(const char* name, int value) { mame_updatestate(name, value); }
