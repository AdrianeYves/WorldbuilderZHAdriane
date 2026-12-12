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

#include "Common/AsciiString.h"

class DataChunkInput;
struct DataChunkInfo;
class MapMetaData;

namespace CoopMapInfo
{

/// Name of the map side that the Nth (1-based) coop player controls: "CoopPlayerN".
void makeSideName(Int coopIndex, AsciiString& sideName);

/// Forget the result of the previous map.
void reset();

/// Chunk parser for the "SidesList" chunk. Records which CoopPlayerN sides the map defines.
Bool parseSidesChunk(DataChunkInput& file, DataChunkInfo* info, void* userData);

/// If the last parsed map defines at least CoopPlayer1 and CoopPlayer2, flags it as a multiplayer map
/// with one player slot per CoopPlayerN side. Does nothing for any other map.
void applyToMetaData(MapMetaData& md);

}
