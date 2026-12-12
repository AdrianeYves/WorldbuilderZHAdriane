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

// CoopMapInfo.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/CoopMapInfo.h"

#include "Common/DataChunk.h"
#include "Common/Dict.h"
#include "Common/NameKeyGenerator.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/NetworkDefs.h"

namespace CoopMapInfo
{

static Int s_numCoopSides = 0;

// Same value as K_SIDES_DATA_VERSION_3 in SidesList.cpp (the version that added build list script data).
static const Int SIDES_DATA_VERSION_WITH_BUILDLIST_SCRIPTS = 3;

//-------------------------------------------------------------------------------------------------
void makeSideName(Int coopIndex, AsciiString& sideName)
{
	sideName.format("CoopPlayer%d", coopIndex);
}

//-------------------------------------------------------------------------------------------------
void reset()
{
	s_numCoopSides = 0;
}

//-------------------------------------------------------------------------------------------------
void applyToMetaData(MapMetaData& md)
{
	if (s_numCoopSides < 2)
		return;

	md.m_numPlayers = s_numCoopSides;
	md.m_isMultiplayer = TRUE;

	// The map cache and the lobby expect one Player_N_Start per player slot. Coop maps do not need them
	// in the map file, so fill in the missing ones to keep the cached data well defined.
	Coord3D defaultPos;
	defaultPos.zero();
	WaypointMap::const_iterator it = md.m_waypoints.find(TheNameKeyGenerator->keyToName(TheKey_InitialCameraPosition));
	if (it != md.m_waypoints.end())
		defaultPos = it->second;

	for (Int i = 1; i <= md.m_numPlayers; ++i)
	{
		AsciiString waypointName;
		waypointName.format("Player_%d_Start", i);
		if (md.m_waypoints.find(waypointName) == md.m_waypoints.end())
			md.m_waypoints[waypointName] = defaultPos;
	}
}

//-------------------------------------------------------------------------------------------------
// Mirrors the layout read by SidesList::ParseSidesDataChunk, but only keeps the side names.
Bool parseSidesChunk(DataChunkInput& file, DataChunkInfo* info, void* /*userData*/)
{
	AsciiString sideNames[MAX_PLAYER_COUNT];
	Int numSides = 0;

	const Int count = file.readInt();
	for (Int i = 0; i < count; ++i)
	{
		const Dict d = file.readDict();
		if (numSides < MAX_PLAYER_COUNT)
			sideNames[numSides++] = d.getAsciiString(TheKey_playerName);

		// Skip this side's build list.
		const Int buildListCount = file.readInt();
		for (Int j = 0; j < buildListCount; ++j)
		{
			file.readAsciiString();	// building name
			file.readAsciiString();	// template name
			file.readReal();	// x
			file.readReal();	// y
			file.readReal();	// z
			file.readReal();	// angle
			file.readByte();	// initially built
			file.readInt();		// num rebuilds
			if (info->version >= SIDES_DATA_VERSION_WITH_BUILDLIST_SCRIPTS)
			{
				file.readAsciiString();	// script
				file.readInt();		// health
				file.readByte();	// whiner
				file.readByte();	// unsellable
				file.readByte();	// repairable
			}
		}
	}

	// Count consecutive CoopPlayer1..N.
	s_numCoopSides = 0;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		AsciiString wanted;
		makeSideName(coopIndex, wanted);

		Bool found = FALSE;
		for (Int i = 0; i < numSides; ++i)
		{
			if (sideNames[i] == wanted)
			{
				found = TRUE;
				break;
			}
		}
		if (!found)
			break;
		++s_numCoopSides;
	}

	return TRUE;
}

}
