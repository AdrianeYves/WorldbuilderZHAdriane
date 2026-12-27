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

// CoopEnemyScaling.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameLogic/CoopEnemyScaling.h"

#include "Common/Dict.h"
#include "Common/Player.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/CoopMapInfo.h"
#include "GameLogic/CoopCampaign.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/GameInfo.h"

namespace CoopEnemyScaling
{

//-------------------------------------------------------------------------------------------------
static Int getNumExtraPlayers(const GameInfo& gameInfo)
{
	Int numPlayers = 0;
	AsciiString sideName;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (CoopCampaign::getSideNameForSlot(gameInfo, i, sideName))
			++numPlayers;
	}
	return std::max(0, numPlayers - 1);
}

//-------------------------------------------------------------------------------------------------
// Rounds to the nearest number. Only uses integers, so all players get the same result.
static Int scaleUp(Int value, Int percent)
{
	const Int64 scaled = ((Int64)value * (100 + percent) + 50) / 100;
	return (Int)std::min(scaled, (Int64)INT_MAX);
}

//-------------------------------------------------------------------------------------------------
static Bool containsName(AsciiString names, const AsciiString& name)
{
	AsciiString token;
	while (names.nextToken(&token))
	{
		if (token == name)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static Bool isEnemySide(const AsciiString& name)
{
	SidesInfo* side = TheSidesList->findSideInfo(name);
	if (!side || name.isEmpty())
		return FALSE;

	const Dict* sideDict = side->getDict();
	if (sideDict->getBool(TheKey_playerIsHuman))
		return FALSE;
	if (sideDict->getAsciiString(TheKey_playerFaction).startsWithNoCase("FactionCivilian"))
		return FALSE;

	Bool isEnemy = FALSE;
	AsciiString coopSideName;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		CoopMapInfo::makeSideName(coopIndex, coopSideName);
		SidesInfo* coopSide = TheSidesList->findSideInfo(coopSideName);
		if (!coopSide)
			break;
		if (coopSideName == name)
			return FALSE;	// An ally that the computer controls

		isEnemy = isEnemy
			|| containsName(coopSide->getDict()->getAsciiString(TheKey_playerEnemies), name)
			|| containsName(sideDict->getAsciiString(TheKey_playerEnemies), coopSideName);
	}
	return isEnemy;
}

//-------------------------------------------------------------------------------------------------
// Cutscenes rely on the exact units of their teams.
static Bool isCutsceneTeam(AsciiString teamName)
{
	teamName.toLower();
	return strstr(teamName.str(), "cine") != nullptr || strstr(teamName.str(), "cutscene") != nullptr;
}

//-------------------------------------------------------------------------------------------------
static void scaleTeam(Dict& teamDict, Int percent)
{
	const NameKeyType countKeys[] =
	{
		TheKey_teamUnitMinCount1, TheKey_teamUnitMaxCount1,
		TheKey_teamUnitMinCount2, TheKey_teamUnitMaxCount2,
		TheKey_teamUnitMinCount3, TheKey_teamUnitMaxCount3,
		TheKey_teamUnitMinCount4, TheKey_teamUnitMaxCount4,
		TheKey_teamUnitMinCount5, TheKey_teamUnitMaxCount5,
		TheKey_teamUnitMinCount6, TheKey_teamUnitMaxCount6,
		TheKey_teamUnitMinCount7, TheKey_teamUnitMaxCount7,
	};

	for (size_t i = 0; i < ARRAY_SIZE(countKeys); ++i)
	{
		Bool exists = FALSE;
		const Int count = teamDict.getInt(countKeys[i], &exists);
		if (exists && count > 0)
			teamDict.setInt(countKeys[i], scaleUp(count, percent));
	}
}

//-------------------------------------------------------------------------------------------------
static void scaleStartingCash(Dict& sideDict, const GameInfo& gameInfo, Int percent)
{
	// The side gets the starting cash of the game plus its own one.
	Bool exists = FALSE;
	const Int ownCash = sideDict.getInt(TheKey_playerStartMoney, &exists);
	const Int gameCash = gameInfo.getStartingCash().countMoney();
	sideDict.setInt(TheKey_playerStartMoney, scaleUp(gameCash + ownCash, percent) - gameCash);
}

//-------------------------------------------------------------------------------------------------
static void scaleBuildSpeed(Dict& sideDict, Int percent)
{
	const char* const names[] = { "HANDICAP_BUILDTIME_GENERIC", "HANDICAP_BUILDTIME_BUILDINGS" };
	for (size_t i = 0; i < ARRAY_SIZE(names); ++i)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(names[i]);
		Bool exists = FALSE;
		const Real mapFactor = sideDict.getReal(key, &exists);
		const Real buildTime = exists ? mapFactor : 1.0f;
		sideDict.setReal(key, buildTime * 100.0f / INT_TO_REAL(100 + percent));
	}
}

//-------------------------------------------------------------------------------------------------
void applyToMap(const GameInfo& gameInfo)
{
	if (!CoopCampaign::isActive())
		return;

	const Int numExtraPlayers = getNumExtraPlayers(gameInfo);
	const CoopOptions& options = gameInfo.getCoopOptions();
	const Int unitsPercent = options.enemyUnitsPercent * numExtraPlayers;
	const Int moneyPercent = options.enemyMoneyPercent * numExtraPlayers;
	const Int buildSpeedPercent = options.enemyBuildSpeedPercent * numExtraPlayers;

	Int i = 0;
	for (; i < TheSidesList->getNumSides(); ++i)
	{
		Dict* sideDict = TheSidesList->getSideInfo(i)->getDict();
		if (!isEnemySide(sideDict->getAsciiString(TheKey_playerName)))
			continue;
		if (moneyPercent > 0)
			scaleStartingCash(*sideDict, gameInfo, moneyPercent);
		if (buildSpeedPercent > 0)
			scaleBuildSpeed(*sideDict, buildSpeedPercent);
	}

	if (unitsPercent <= 0)
		return;
	for (i = 0; i < TheSidesList->getNumTeams(); ++i)
	{
		Dict* teamDict = TheSidesList->getTeamInfo(i)->getDict();
		if (isEnemySide(teamDict->getAsciiString(TheKey_teamOwner)) && !isCutsceneTeam(teamDict->getAsciiString(TheKey_teamName)))
			scaleTeam(*teamDict, unitsPercent);
	}
}

//-------------------------------------------------------------------------------------------------
Int scaleScriptCash(const Player& player, Int cash)
{
	if (!TheGameInfo || cash <= 0 || TheGameInfo->getCoopOptions().enemyMoneyPercent <= 0)
		return cash;
	if (!CoopCampaign::isActive() || !isEnemySide(KEYNAME(player.getPlayerNameKey())))
		return cash;

	return scaleUp(cash, TheGameInfo->getCoopOptions().enemyMoneyPercent * getNumExtraPlayers(*TheGameInfo));
}

//-------------------------------------------------------------------------------------------------
Int getNumExtraPlayers()
{
	if (!TheGameInfo || !CoopCampaign::isActive())
		return 0;
	return getNumExtraPlayers(*TheGameInfo);
}

//-------------------------------------------------------------------------------------------------
Real getBuildingMaxHealth(const Object* obj, Real maxHealth)
{
	if (!TheGameInfo || !obj || maxHealth <= 0.0f || TheGameInfo->getCoopOptions().enemyBuildingHealthPercent <= 0)
		return maxHealth;
	if (!obj->isKindOf(KINDOF_STRUCTURE) || !CoopCampaign::isActive())
		return maxHealth;
	const Player* owner = obj->getControllingPlayer();
	if (!owner || !isEnemySide(KEYNAME(owner->getPlayerNameKey())))
		return maxHealth;

	const Int percent = TheGameInfo->getCoopOptions().enemyBuildingHealthPercent * getNumExtraPlayers(*TheGameInfo);
	return maxHealth * INT_TO_REAL(100 + percent) / 100.0f;
}

//-------------------------------------------------------------------------------------------------
void scaleBuildingHealth(Object* obj)
{
	BodyModuleInterface* body = obj ? obj->getBodyModule() : nullptr;
	if (!body)
		return;
	const Real maxHealth = body->getMaxHealth();
	const Real newMaxHealth = getBuildingMaxHealth(obj, maxHealth);
	if (newMaxHealth != maxHealth)
		body->setMaxHealth(newMaxHealth, PRESERVE_RATIO);
}

}

#endif // ENABLE_COOP_CAMPAIGN
