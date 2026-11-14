// Test program: runs one game of the plugin for a number of FFB loop iterations against deterministic
// mocks and writes what it asks (effects, memory writes, hooks...) to a trace file.
// Usage: harness <trace> <gameId> <seed> <ticks> [rom]
// With a rom (MAME, Supermodel, Flycast), random outputs are sent, named as in the file of the
// HARNESS_OUTPUTS variable (one name per line).
#include <Windows.h>
#include <string>
#include <vector>
#include <fstream>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mock.h"
#undef main // SDL.h renames it SDL_main

void HarnessOpenTrace(const char* path);
void HarnessCloseTrace();
void HarnessCallDetours();
// support.cpp, generated from the DllMain.cpp of the plugin tree (difftest.py)
void HarnessBindEffects();
void* HarnessCreateGame(int id);
void HarnessUpdate(void* game);
int HarnessJoystick1();
int HarnessJoystick2();
void HarnessConfig(std::vector<std::pair<const char*, int>>& values);
// MAME outputs: the game name, then the outputs (mame.cpp)
void HarnessMameGame(const char* name);
void HarnessMameOutput(const char* name, int value);

static uint64_t Mix(uint64_t x)
{
	x += 0x9E3779B97F4A7C15ull;
	x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
	x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
	return x ^ (x >> 31);
}

static std::vector<std::string> OutputNames()
{
	std::vector<std::string> names;
	const char* path = getenv("HARNESS_OUTPUTS");
	if (path)
	{
		std::ifstream file(path);
		std::string line;
		while (std::getline(file, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			if (!line.empty())
				names.push_back(line);
		}
	}
	if (names.empty())
		names.push_back("other_output");
	return names;
}

static bool EndsWith(const std::string& text, const char* end)
{
	size_t n = strlen(end);
	return text.size() >= n && text.compare(text.size() - n, n, end) == 0;
}

static int OutputValue(uint64_t r, const std::string& name)
{
	unsigned pick = (unsigned)(r % 20);
	r >>= 8;
	if (EndsWith(name, "midiffb"))
	{
		static const int commands[] = { 0x80, 0x84, 0x85, 0x86, 0x81, 0x00 };
		return (commands[r % 6] << 16) | (int)(((r >> 4) % 3) << 8) | (int)((r >> 8) & 0xFF);
	}
	if (pick < 3) return 0;
	if (pick < 6) return (int)(r % 3);
	if (pick < 16) return (int)(r & 0xFF);
	if (pick < 18) return (int)(r % 0x200);
	return (int)(r % 81) - 40;
}

int main(int argc, char** argv)
{
	if (argc < 5)
	{
		fprintf(stderr, "usage: harness <trace> <gameId> <seed> <ticks> [rom]\n");
		return 1;
	}
	HarnessInstallFaultHandler();
	HarnessOpenTrace(argv[1]);
	int gameId = atoi(argv[2]);
	g_seed = (uint64_t)_strtoui64(argv[3], NULL, 10);
	int ticks = atoi(argv[4]);
	// a rom name may end with a new line (Flycast game names), written as the two characters \ and n
	std::string romName = argc > 5 ? argv[5] : "";
	for (size_t p; (p = romName.find("\\n")) != std::string::npos;)
		romName.replace(p, 2, "\n");
	const char* rom = argc > 5 ? romName.c_str() : NULL;
	const std::vector<std::string> outputNames = OutputNames();

	HarnessBindEffects();
	std::vector<std::pair<const char*, int>> previous;
	HarnessConfig(previous);
	for (auto& v : previous)
		Trace("C %s %d", v.first, v.second);

	void* game = HarnessCreateGame(gameId);
	Trace(game ? "Game created" : "No game");

	for (g_tick = 0; g_tick < ticks; g_tick++)
	{
		HarnessBeginTick(HarnessJoystick1(), HarnessJoystick2());
		if (game)
			HarnessUpdate(game);
		HarnessCallDetours();

		if (rom)
		{
			if (g_tick == 1)
				HarnessMameGame(rom);
			if (g_tick >= 1)
			{
				uint64_t h = Mix(g_seed * 1000003 + (uint64_t)g_tick);
				int events = (int)(h % 6);
				for (int i = 0; i < events; i++)
				{
					uint64_t r = Mix(h + (uint64_t)i * 7777);
					const std::string& name = outputNames[r % outputNames.size()];
					int value = OutputValue(r >> 8, name);
					Trace("O %s %d", name.c_str(), value);
					HarnessMameOutput(name.c_str(), value);
				}
			}
		}

		HarnessAdvance(16);

		std::vector<std::pair<const char*, int>> current;
		HarnessConfig(current);
		for (size_t i = 0; i < current.size(); i++)
		{
			if (i >= previous.size() || current[i].second != previous[i].second)
				Trace("C %s %d", current[i].first, current[i].second);
		}
		previous = current;
	}

	HarnessRunThreads();
	Trace("End");
	HarnessCloseTrace();
	return 0;
}
