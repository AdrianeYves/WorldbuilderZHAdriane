/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

// CoopMapInfo.h
// Reads the side names of a map while it is being cached, so that a map defining sides named
// "CoopPlayer1", "CoopPlayer2", ... is offered as a multiplayer map with that many player slots,
// without needing Player_N_Start waypoints.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

class DataChunkInput;
struct DataChunkInfo;
class MapMetaData;

namespace CoopMapInfo
{

/// What the map file defines for one CoopPlayerN side.
struct SideInfo
{
	SideInfo() : hasColor(FALSE), color(0), hasStartWaypoint(FALSE) {}

	AsciiString faction;	///< player template name
	Bool hasColor;				///< FALSE if the side uses the preferred color of its faction
	Int color;						///< 0xRRGGBB, only valid if hasColor is set
	Bool hasStartWaypoint;	///< the map has the waypoint Coop_Player_N, so the player gets a starting base there
};

/// Name of the map side that the Nth (1-based) coop player controls: "CoopPlayerN".
void makeSideName(Int coopIndex, AsciiString& sideName);

/// Waypoints of the Nth (1-based) coop player: "Coop_Player_N" for the command center and the
/// optional "Coop_Player_N_Rally" for the starting units, like Player_N_Start and Player_N_Rally.
void makeStartWaypointNames(Int coopIndex, AsciiString& startName, AsciiString& rallyName);

/// Waypoints of the Nth (1-based) coop player if a computer plays it: "Coop_Player_AI_N" and the optional
/// "Coop_Player_AI_N_Rally". The computer player then gets the skirmish AI, see CoopAllyAI.
void makeAIStartWaypointNames(Int coopIndex, AsciiString& startName, AsciiString& rallyName);

/// Forget the result of the previous map.
void reset();

/// Chunk parser for the "SidesList" chunk. Records which CoopPlayerN sides the map defines.
Bool parseSidesChunk(DataChunkInput& file, DataChunkInfo* info, void* userData);

/// If the last parsed map defines at least CoopPlayer1 and CoopPlayer2, flags it as a multiplayer map
/// with one player slot per CoopPlayerN side. Does nothing for any other map.
void applyToMetaData(MapMetaData& md);

/// Number of CoopPlayerN sides of a map in the map cache, or 0 if it is not a coop map.
Int getNumSides(const AsciiString& mapName);

/// Same as getNumSides() > 0, but only opens the map file if the cached data looks like a coop map. Use
/// this to check many maps.
Bool isCoopMap(const MapMetaData& md);

/// Info about side CoopPlayer<sideIndex + 1>. Returns nullptr if the map has no such side.
const SideInfo* getSide(const AsciiString& mapName, Int sideIndex);

}

#endif // ENABLE_COOP_CAMPAIGN
