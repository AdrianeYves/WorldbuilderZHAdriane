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

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopMapInfo.h"

#include "Common/DataChunk.h"
#include "Common/Dict.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/NameKeyGenerator.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/NetworkDefs.h"

namespace CoopMapInfo
{

// Result of the last parsed map.
static Int s_numCoopSides = 0;
static SideInfo s_coopSides[MAX_SLOTS];

// The last map that was looked up by name. Read from the map file instead of the map cache, so that the
// format of MapCache.ini does not change.
static AsciiString s_lookupMapName;
static UnsignedInt s_lookupMapCRC = 0;
static Int s_lookupNumSides = 0;
static SideInfo s_lookupSides[MAX_SLOTS];

// Bit N-1 is set if the map that is being looked up has the waypoint Coop_Player_N.
static Int s_startWaypointMask = 0;

// Same value as K_SIDES_DATA_VERSION_3 in SidesList.cpp (the version that added build list script data).
static const Int SIDES_DATA_VERSION_WITH_BUILDLIST_SCRIPTS = 3;

//-------------------------------------------------------------------------------------------------
void makeSideName(Int coopIndex, AsciiString& sideName)
{
	sideName.format("CoopPlayer%d", coopIndex);
}

//-------------------------------------------------------------------------------------------------
void makeStartWaypointNames(Int coopIndex, AsciiString& startName, AsciiString& rallyName)
{
	startName.format("Coop_Player_%d", coopIndex);
	rallyName.format("Coop_Player_%d_Rally", coopIndex);
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @feature AdrianeYves 24/12/2026 Start of the skirmish AI of a computer player.
void makeAIStartWaypointNames(Int coopIndex, AsciiString& startName, AsciiString& rallyName)
{
	startName.format("Coop_Player_AI_%d", coopIndex);
	rallyName.format("Coop_Player_AI_%d_Rally", coopIndex);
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

	// The map cache and the lobby expect one Player_N_Start per player slot. Coop maps do not use them, so
	// all get the same position to keep the cached data well defined. See isCoopMap.
	Coord3D defaultPos;
	defaultPos.zero();
	WaypointMap::const_iterator it = md.m_waypoints.find(TheNameKeyGenerator->keyToName(TheKey_InitialCameraPosition));
	if (it != md.m_waypoints.end())
		defaultPos = it->second;

	for (Int i = 1; i <= md.m_numPlayers; ++i)
	{
		AsciiString waypointName;
		waypointName.format("Player_%d_Start", i);
		md.m_waypoints[waypointName] = defaultPos;
	}
}

//-------------------------------------------------------------------------------------------------
// Mirrors the layout read by SidesList::ParseSidesDataChunk, but only keeps the names, factions and colors.
Bool parseSidesChunk(DataChunkInput& file, DataChunkInfo* info, void* /*userData*/)
{
	AsciiString sideNames[MAX_PLAYER_COUNT];
	SideInfo sideInfos[MAX_PLAYER_COUNT];
	Int numSides = 0;

	const Int count = file.readInt();
	for (Int i = 0; i < count; ++i)
	{
		const Dict d = file.readDict();
		if (numSides < MAX_PLAYER_COUNT)
		{
			sideNames[numSides] = d.getAsciiString(TheKey_playerName);
			sideInfos[numSides].faction = d.getAsciiString(TheKey_playerFaction);
			sideInfos[numSides].color = d.getInt(TheKey_playerColor, &sideInfos[numSides].hasColor);
			++numSides;
		}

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
				s_coopSides[s_numCoopSides] = sideInfos[i];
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

//-------------------------------------------------------------------------------------------------
// Mirrors the layout read by ParseObjectDataChunk in MapUtil.cpp, but only looks for Coop_Player_N waypoints.
static Bool parseObjectChunk(DataChunkInput& file, DataChunkInfo* info, void* /*userData*/)
{
	file.readReal();	// x
	file.readReal();	// y
	file.readReal();	// z
	file.readReal();	// angle
	file.readInt();		// flags
	file.readAsciiString();	// template name
	if (info->version < K_OBJECTS_VERSION_2)
		return TRUE;

	const Dict d = file.readDict();
	if (d.getType(TheKey_waypointID) != Dict::DICT_INT)
		return TRUE;

	const AsciiString waypointName = d.getAsciiString(TheKey_waypointName);
	AsciiString startName;
	AsciiString rallyName;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		makeStartWaypointNames(coopIndex, startName, rallyName);
		if (waypointName == startName)
			s_startWaypointMask |= 1 << (coopIndex - 1);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool parseObjectsChunk(DataChunkInput& file, DataChunkInfo* info, void* userData)
{
	file.m_currentObject = nullptr;
	file.registerParser("Object", info->label, parseObjectChunk);
	return file.parse(userData);
}

//-------------------------------------------------------------------------------------------------
static void lookUpMap(const AsciiString& mapName)
{
	const MapMetaData* md = TheMapCache ? TheMapCache->findMap(mapName) : nullptr;
	if (!md || !md->m_isMultiplayer)
	{
		s_lookupMapName.clear();
		s_lookupNumSides = 0;
		return;
	}

	if (s_lookupMapName == md->m_fileName && s_lookupMapCRC == md->m_CRC)
		return;

	s_lookupMapName = md->m_fileName;
	s_lookupMapCRC = md->m_CRC;
	s_lookupNumSides = 0;

	CachedFileInputStream stream;
	if (!stream.open(md->m_fileName))
		return;

	reset();
	s_startWaypointMask = 0;
	DataChunkInput file(&stream);
	file.registerParser("SidesList", AsciiString::TheEmptyString, parseSidesChunk);
	file.registerParser("ObjectsList", AsciiString::TheEmptyString, parseObjectsChunk);
	if (!file.parse(nullptr) || s_numCoopSides < 2)
		return;

	s_lookupNumSides = s_numCoopSides;
	for (Int i = 0; i < s_lookupNumSides; ++i)
	{
		s_lookupSides[i] = s_coopSides[i];
		s_lookupSides[i].hasStartWaypoint = (s_startWaypointMask & (1 << i)) != 0;
	}
}

//-------------------------------------------------------------------------------------------------
Int getNumSides(const AsciiString& mapName)
{
	lookUpMap(mapName);
	return s_lookupNumSides;
}

//-------------------------------------------------------------------------------------------------
Bool isCoopMap(const MapMetaData& md)
{
	if (!md.m_isMultiplayer)
		return FALSE;

	// See applyToMetaData. Hardly any other map has two players starting at the very same position.
	WaypointMap::const_iterator first = md.m_waypoints.find("Player_1_Start");
	WaypointMap::const_iterator second = md.m_waypoints.find("Player_2_Start");
	if (first == md.m_waypoints.end() || second == md.m_waypoints.end())
		return FALSE;
	if (first->second.x != second->second.x || first->second.y != second->second.y)
		return FALSE;

	return getNumSides(md.m_fileName) > 0;
}

//-------------------------------------------------------------------------------------------------
const SideInfo* getSide(const AsciiString& mapName, Int sideIndex)
{
	if (sideIndex < 0 || sideIndex >= getNumSides(mapName))
		return nullptr;
	return &s_lookupSides[sideIndex];
}

}

#endif // ENABLE_COOP_CAMPAIGN
