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

// CoopNextMission.h
// Lets the players continue with the next mission of a coop campaign from the score screen. The host
// opens a new lobby with the next map and the other players join it. Every player decides alone.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/UnicodeString.h"

namespace CoopNextMission
{

/// Call when the score screen opens, while the map of the ended game is still known.
/// Returns TRUE if a mission was won that is followed by another one.
Bool isAvailable();

/// Text of the button that continues with the next mission.
UnicodeString getButtonText();

/// The player wants to continue. Call before leaving the score screen.
void start();

/// Call continuously while the LAN lobby is open. Opens or joins the game of the next mission.
void updateLanLobby();

/// Call when the LAN lobby closes.
void cancel();

}

#endif // ENABLE_COOP_CAMPAIGN
