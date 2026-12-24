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

// CoopAllyAI.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 The skirmish AI for computer players of coop maps.

#include "GameLogic/CoopAllyAI.h"

#include <vector>

#include "Common/DataChunk.h"
#include "Common/Dict.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/Team.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/CoopMapInfo.h"
#include "GameLogic/CoopAllyBuild.h"
#include "GameLogic/CoopAllyOrders.h"
#include "GameLogic/CoopBattlefield.h"
#include "GameLogic/CoopCampaign.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

namespace CoopAllyAI
{

static const char* const SKIRMISH_SCRIPTS_FILE = "Data\\Scripts\\SkirmishScripts.scb";

// What SkirmishScripts.scb holds. Read for each game that has a skirmish ally and freed once the
// players are created.
static AsciiString s_playerNames[MAX_PLAYER_COUNT];	///< "SkirmishAmerica", "SkirmishChina", ...
static ScriptList* s_scriptLists[MAX_PLAYER_COUNT];	///< the scripts of the player of the same index
static Int s_numScriptLists = 0;
static Int s_numPlayerNames = 0;
static std::vector<Dict> s_teams;

static std::vector<AsciiString> s_allyTeamNames;	///< the skirmish teams that the allies got

static Int s_allyMask = 0;		///< bit N-1 is set if CoopPlayerN gets the skirmish AI
static Int s_pendingMask = 0;	///< the allies that did not get their scripts and teams yet

//-------------------------------------------------------------------------------------------------
static void freeSkirmishScripts()
{
	for (Int i = 0; i < s_numScriptLists; ++i)
		deleteInstance(s_scriptLists[i]);
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		s_scriptLists[i] = nullptr;
		s_playerNames[i].clear();
	}
	s_numScriptLists = 0;
	s_numPlayerNames = 0;
	s_teams.clear();
}

//-------------------------------------------------------------------------------------------------
static Bool parsePlayersChunk(DataChunkInput& file, DataChunkInfo* info, void* userData)
{
	// Same format as ParsePlayersDataChunk of the SidesList.
	const Int hasDicts = info->version >= 2 ? file.readInt() : 0;
	const Int numNames = file.readInt();
	for (Int i = 0; i < numNames; ++i)
	{
		AsciiString name = file.readAsciiString();
		if (hasDicts)
			file.readDict();
		if (i < MAX_PLAYER_COUNT)
		{
			s_playerNames[i] = name;
			s_numPlayerNames = i + 1;
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool parseTeamsChunk(DataChunkInput& file, DataChunkInfo* info, void* userData)
{
	while (!file.atEndOfChunk())
		s_teams.push_back(file.readDict());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool loadSkirmishScripts()
{
	if (s_numScriptLists > 0)
		return TRUE;

	CachedFileInputStream stream;
	if (!stream.open(SKIRMISH_SCRIPTS_FILE))
	{
		DEBUG_LOG(("CoopAllyAI - Unable to open '%s'", SKIRMISH_SCRIPTS_FILE));
		return FALSE;
	}

	DataChunkInput file(&stream);
	file.registerParser("PlayerScriptsList", AsciiString::TheEmptyString, ScriptList::ParseScriptsDataChunk);
	file.registerParser("ScriptsPlayers", AsciiString::TheEmptyString, parsePlayersChunk);
	file.registerParser("ScriptTeams", AsciiString::TheEmptyString, parseTeamsChunk);
	const Bool ok = file.parse(nullptr);
	s_numScriptLists = ScriptList::getReadScripts(s_scriptLists);
	if (!ok)
	{
		DEBUG_LOG(("CoopAllyAI - Unable to read '%s'", SKIRMISH_SCRIPTS_FILE));
		freeSkirmishScripts();
		return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// The skirmish player of SkirmishScripts.scb whose scripts are for the faction of the side, like
/// "SkirmishAmerica" for the side America. -1 if there is none.
static Int findSkirmishPlayer(const AsciiString& side)
{
	AsciiString name;
	name.format("Skirmish%s", side.str());
	for (Int i = 0; i < s_numPlayerNames && i < s_numScriptLists; ++i)
	{
		if (s_playerNames[i] == name && s_scriptLists[i])
			return i;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
static const PlayerTemplate* findFaction(const Dict& sideDict)
{
	return ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY(sideDict.getAsciiString(TheKey_playerFaction)));
}

//-------------------------------------------------------------------------------------------------
static Int findSideIndex(const AsciiString& sideName)
{
	AsciiString name;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		CoopMapInfo::makeSideName(coopIndex, name);
		if (name == sideName)
			return coopIndex - 1;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
static GameDifficulty getSlotDifficulty(const GameSlot& slot)
{
	switch (slot.getState())
	{
		case SLOT_EASY_AI: return DIFFICULTY_EASY;
		case SLOT_BRUTAL_AI: return DIFFICULTY_HARD;
		default: return DIFFICULTY_NORMAL;
	}
}

//-------------------------------------------------------------------------------------------------
void prepare(const GameInfo& gameInfo)
{
	freeSkirmishScripts();
	CoopBattlefield::reset();
	CoopAllyOrders::reset();
	CoopAllyBuild::reset();
	s_allyTeamNames.clear();
	s_allyMask = 0;
	s_pendingMask = 0;

	if (!CoopCampaign::isActive() || !gameInfo.getCoopOptions().useNewAI)
		return;

	for (Int slotIndex = 0; slotIndex < MAX_SLOTS; ++slotIndex)
	{
		const GameSlot* slot = gameInfo.getConstSlot(slotIndex);
		AsciiString sideName;
		if (!slot || !slot->isAI() || !CoopCampaign::getSideNameForSlot(gameInfo, slotIndex, sideName))
			continue;

		const Int sideIndex = findSideIndex(sideName);
		AsciiString startName;
		AsciiString rallyName;
		CoopMapInfo::makeAIStartWaypointNames(sideIndex + 1, startName, rallyName);
		if (sideIndex < 0 || !TheTerrainLogic->getWaypointByName(startName))
			continue;

		SidesInfo* side = TheSidesList->findSideInfo(sideName);
		const PlayerTemplate* faction = side ? findFaction(*side->getDict()) : nullptr;
		if (!faction || faction->getStartingBuilding().isEmpty())
			continue;

		if (!loadSkirmishScripts())
			return;
		if (findSkirmishPlayer(faction->getSide()) < 0)
		{
			DEBUG_LOG(("CoopAllyAI - SkirmishScripts.scb has no scripts for the side %s", faction->getSide().str()));
			continue;
		}

		// The skirmish scripts and teams get the start index as suffix, so each ally has its own. Script
		// conditions count start positions from 1, so CoopPlayerN is at start position N for them.
		Dict* d = side->getDict();
		d->setInt(TheKey_multiplayerStartIndex, sideIndex);
		d->setInt(TheKey_skirmishDifficulty, getSlotDifficulty(*slot));
		s_allyMask |= 1 << sideIndex;
	}

	s_pendingMask = s_allyMask;
	if (s_allyMask == 0)
		freeSkirmishScripts();
}

//-------------------------------------------------------------------------------------------------
Bool isAllySide(const AsciiString& sideName)
{
	// Single player games have no lobby, so prepare() was not called for them.
	if (!TheGameInfo)
		return FALSE;
	const Int sideIndex = findSideIndex(sideName);
	return sideIndex >= 0 && (s_allyMask & (1 << sideIndex)) != 0;
}

//-------------------------------------------------------------------------------------------------
Bool getStartWaypointNames(Int sideIndex, AsciiString& startName, AsciiString& rallyName)
{
	if (!TheGameInfo || sideIndex < 0 || sideIndex >= MAX_SLOTS || (s_allyMask & (1 << sideIndex)) == 0)
		return FALSE;
	CoopMapInfo::makeAIStartWaypointNames(sideIndex + 1, startName, rallyName);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// What the copy of the skirmish scripts of an ally calls differently than the original.
struct Renames
{
	AsciiString oldTeam;	///< the default team of the skirmish player
	AsciiString newTeam;	///< the default team of the side of the ally
	AsciiString oldAreas[CoopBattlefield::AREA_COUNT];
	AsciiString newAreas[CoopBattlefield::AREA_COUNT];
	AsciiString oldRoutes[CoopBattlefield::ROUTE_COUNT];
	AsciiString newRoutes[CoopBattlefield::ROUTE_COUNT];
};

//-------------------------------------------------------------------------------------------------
static void renameParameter(Parameter* parm, const Renames& renames)
{
	if (!parm)
		return;

	switch (parm->getParameterType())
	{
		case Parameter::TEAM:
			if (parm->getString() == renames.oldTeam)
				parm->friend_setString(renames.newTeam);
			break;
		case Parameter::TRIGGER_AREA:
			for (Int i = 0; i < CoopBattlefield::AREA_COUNT; ++i)
			{
				if (parm->getString() == renames.oldAreas[i])
				{
					parm->friend_setString(renames.newAreas[i]);
					break;
				}
			}
			break;
		case Parameter::SKIRMISH_WAYPOINT_PATH:
			for (Int i = 0; i < CoopBattlefield::ROUTE_COUNT; ++i)
			{
				if (parm->getString() == renames.oldRoutes[i])
				{
					parm->friend_setString(renames.newRoutes[i]);
					break;
				}
			}
			break;
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
static void renameInActions(ScriptAction* action, const Renames& renames)
{
	for (; action; action = action->getNext())
	{
		for (Int i = 0; i < action->getNumParameters(); ++i)
			renameParameter(action->getParameter(i), renames);
	}
}

//-------------------------------------------------------------------------------------------------
static void renameInScript(Script* script, const Renames& renames)
{
	for (OrCondition* orCondition = script->getOrCondition(); orCondition; orCondition = orCondition->getNextOrCondition())
	{
		for (Condition* condition = orCondition->getFirstAndCondition(); condition; condition = condition->getNext())
		{
			for (Int i = 0; i < condition->getNumParameters(); ++i)
				renameParameter(condition->getParameter(i), renames);
		}
	}
	renameInActions(script->getAction(), renames);
	renameInActions(script->getFalseAction(), renames);
}

//-------------------------------------------------------------------------------------------------
static void makeRenames(Int sideIndex, const AsciiString& sideName, const AsciiString& templatePlayerName,
	const AsciiString& qualifier, Renames& renames)
{
	// The scripts use the default team of the skirmish player for its buildings. The ally keeps the
	// default team of its side.
	renames.oldTeam.format("team%s%s", templatePlayerName.str(), qualifier.str());
	renames.newTeam.format("team%s", sideName.str());

	// Each ally gets areas and paths of its own, made while the game runs. See CoopBattlefield.
	const char* const skirmishAreas[CoopBattlefield::AREA_COUNT] =
	{
		MY_INNER_PERIMETER, MY_OUTER_PERIMETER, ENEMY_INNER_PERIMETER, ENEMY_OUTER_PERIMETER, "CombatZone"
	};
	for (Int i = 0; i < CoopBattlefield::AREA_COUNT; ++i)
	{
		renames.oldAreas[i] = skirmishAreas[i];
		CoopBattlefield::makeAreaName(sideIndex, (CoopBattlefield::Area)i, renames.newAreas[i]);
	}
	const char* const skirmishRoutes[CoopBattlefield::ROUTE_COUNT] = { SKIRMISH_CENTER, SKIRMISH_FLANK, SKIRMISH_BACKDOOR };
	for (Int i = 0; i < CoopBattlefield::ROUTE_COUNT; ++i)
	{
		renames.oldRoutes[i] = skirmishRoutes[i];
		CoopBattlefield::makeRouteName(sideIndex, (CoopBattlefield::Route)i, renames.newRoutes[i]);
	}
}

//-------------------------------------------------------------------------------------------------
/// Same names as the skirmish players get in Player::init: the name with the start index appended.
static void qualifyTeam(Dict& teamDict, const AsciiString& qualifier, const AsciiString& ownerName)
{
	AsciiString newName;
	newName.format("%s%s", teamDict.getAsciiString(TheKey_teamName).str(), qualifier.str());
	teamDict.setAsciiString(TheKey_teamName, newName);
	teamDict.setAsciiString(TheKey_teamOwner, ownerName);

	const NameKeyType scriptKeys[] =
	{
		TheKey_teamOnCreateScript,
		TheKey_teamOnIdleScript,
		TheKey_teamOnUnitDestroyedScript,
		TheKey_teamOnDestroyedScript,
		TheKey_teamEnemySightedScript,
		TheKey_teamAllClearScript,
		TheKey_teamProductionCondition
	};
	Bool exists;
	for (Int i = 0; i < ARRAY_SIZE(scriptKeys); ++i)
	{
		AsciiString script = teamDict.getAsciiString(scriptKeys[i], &exists);
		if (exists && script.isNotEmpty())
		{
			newName.format("%s%s", script.str(), qualifier.str());
			teamDict.setAsciiString(scriptKeys[i], newName);
		}
	}
	for (Int i = 0; i < MAX_GENERIC_SCRIPTS; ++i)
	{
		AsciiString keyName;
		keyName.format("%s%d", TheNameKeyGenerator->keyToName(TheKey_teamGenericScriptHook).str(), i);
		AsciiString script = teamDict.getAsciiString(NAMEKEY(keyName), &exists);
		if (exists && script.isNotEmpty())
		{
			newName.format("%s%s", script.str(), qualifier.str());
			teamDict.setAsciiString(NAMEKEY(keyName), newName);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void attachToPlayer(Player& player, const Dict& sideDict)
{
	const AsciiString sideName = sideDict.getAsciiString(TheKey_playerName);
	const Int sideIndex = findSideIndex(sideName);
	const PlayerTemplate* faction = findFaction(sideDict);
	const Int skirmishIndex = faction ? findSkirmishPlayer(faction->getSide()) : -1;
	if (sideIndex < 0 || skirmishIndex < 0)
		return;

	const AsciiString& templatePlayerName = s_playerNames[skirmishIndex];
	AsciiString qualifier;
	qualifier.format("%d", player.getMpStartIndex());
	AsciiString qualifiedTemplatePlayerName;
	qualifiedTemplatePlayerName.format("%s%s", templatePlayerName.str(), qualifier.str());

	Renames renames;
	makeRenames(sideIndex, sideName, templatePlayerName, qualifier, renames);

	SidesInfo* side = TheSidesList->getSideInfo(player.getPlayerIndex());
	ScriptList* scripts = side->getScriptList();
	if (!scripts)
	{
		scripts = newInstance(ScriptList);
		side->setScriptList(scripts);
	}

	// The copy goes after the scripts of the map, which stay as they are.
	const Int APPEND = 0x7fffffff;
	ScriptList* source = s_scriptLists[skirmishIndex];
	for (ScriptGroup* group = source->getScriptGroup(); group; group = group->getNext())
	{
		ScriptGroup* copy = group->duplicateAndQualify(qualifier, qualifiedTemplatePlayerName, sideName);
		for (Script* script = copy->getScript(); script; script = script->getNext())
			renameInScript(script, renames);
		scripts->addGroup(copy, APPEND);
	}
	for (Script* script = source->getScript(); script; script = script->getNext())
	{
		Script* copy = script->duplicateAndQualify(qualifier, qualifiedTemplatePlayerName, sideName);
		renameInScript(copy, renames);
		scripts->addScript(copy, APPEND);
	}

	AsciiString templateDefaultTeam;
	templateDefaultTeam.format("team%s", templatePlayerName.str());
	for (size_t i = 0; i < s_teams.size(); ++i)
	{
		if (s_teams[i].getAsciiString(TheKey_teamOwner) != templatePlayerName)
			continue;
		if (s_teams[i].getAsciiString(TheKey_teamName) == templateDefaultTeam)
			continue;
		Dict teamDict(s_teams[i]);
		qualifyTeam(teamDict, qualifier, sideName);
		if (!TheSidesList->findTeamInfo(teamDict.getAsciiString(TheKey_teamName)))
		{
			TheSidesList->addTeam(&teamDict);
			s_allyTeamNames.push_back(teamDict.getAsciiString(TheKey_teamName));
		}
	}

	s_pendingMask &= ~(1 << sideIndex);
	if (s_pendingMask == 0)
		freeSkirmishScripts();
}

//-------------------------------------------------------------------------------------------------
Bool isOrderableTeam(const Team& team)
{
	const AsciiString& name = team.getName();
	Bool isSkirmishTeam = FALSE;
	for (size_t i = 0; i < s_allyTeamNames.size() && !isSkirmishTeam; ++i)
		isSkirmishTeam = s_allyTeamNames[i] == name;
	if (!isSkirmishTeam)
		return FALSE;

	// The teams of the skirmish scripts that stay in the base or do other work, by their names in
	// SkirmishScripts.scb, like "USA CT - Base Def 1" or "China Garrison P1 B1".
	static const char* const STAY_HOME_WORDS[] = { "Base Def", "Garrison", "Dozer", "Expander", "Capture" };
	for (Int i = 0; i < ARRAY_SIZE(STAY_HOME_WORDS); ++i)
	{
		if (strstr(name.str(), STAY_HOME_WORDS[i]))
			return FALSE;
	}
	return TRUE;
}

}

#endif // ENABLE_COOP_CAMPAIGN
