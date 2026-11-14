/*This file is part of FFB Arcade Plugin.
FFB Arcade Plugin is free software : you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
FFB Arcade Plugin is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.See the
GNU General Public License for more details.
You should have received a copy of the GNU General Public License
along with FFB Arcade Plugin.If not, see < https://www.gnu.org/licenses/>.
*/

#include <string.h>
#include "OutputBoard.h"
#include "../Core/Settings.h"

namespace ffb
{
	OutputBoard::OutputBoard()
		: wheel(MainWheel()), device2(SecondDevice()), device3(ThirdDevice())
	{
	}

	// MAME names the outputs of a device after its tag: in MAME 0.289 the games whose board is the
	// "mainpcb" device (Hard Drivin', Race Drivin', the X Board and System 32 games) send "mainpcb:wheel",
	// "mainpcb:lamp1"... The name without that prefix.
	static const char* WithoutMainBoard(const char* name)
	{
		static const char prefix[] = "mainpcb:";
		const size_t length = sizeof(prefix) - 1;
		return strncmp(name, prefix, length) == 0 ? name + length : name;
	}

	bool OutputBoard::Is(const char* name, std::initializer_list<const char*> outputs)
	{
		const char* shortName = WithoutMainBoard(name);
		for (const char* output : outputs)
		{
			if (strcmp(name, output) == 0 || strcmp(shortName, output) == 0)
				return true;
		}
		return false;
	}

	void OutputBoard::SendConstant(Direction direction, double strength)
	{
		static const bool kept = Settings::Int(L"UseConstantInf", 1) != 0;
		if (kept)
			wheel.KeptConstant(direction, strength);
		else
			wheel.Constant(direction, strength);
	}

	void OutputBoard::StopConstant()
	{
		SendConstant(Direction::FromLeft, 0.0);
		SendConstant(Direction::FromRight, 0.0);
	}

	Direction OutputBoard::Reversible(Direction direction)
	{
		static const bool reverse = Settings::Int(L"ReverseDirection", 0) != 0;
		return reverse ? Opposite(direction) : direction;
	}
}
