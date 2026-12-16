/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// CoopIntro.h
// Plays the mission intro of a coop campaign before the multiplayer load screen appears.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

namespace CoopIntro
{

/// Plays the intro movie that the campaigncoop.ini defines for this map. The objectives, unit names,
/// location and briefing voice are presented on top of the movie if the mission defines any of them.
/// Does nothing if the map is not part of a coop campaign. Every player can skip it with ESC.
void play(const AsciiString& mapName);

}

#endif // ENABLE_COOP_CAMPAIGN
