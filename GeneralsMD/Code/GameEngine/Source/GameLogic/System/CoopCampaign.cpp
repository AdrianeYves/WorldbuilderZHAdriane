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

// CoopCampaign.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameLogic/CoopCampaign.h"

#include "Common/Dict.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/CoopPopup.h"
#include "GameClient/GameText.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/CoopAllyAI.h"
#include "GameLogic/CoopDebug.h"
#include "GameLogic/CoopEnemyScaling.h"
#include "GameLogic/CoopVote.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/CoopLobby.h"
#include "GameNetwork/GameInfo.h"

namespace CoopCampaign
{

//-------------------------------------------------------------------------------------------------
static Bool isControllingSlot(const GameSlot* slot)
{
	return slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
}

//-------------------------------------------------------------------------------------------------
static void makeSideName(Int coopIndex, AsciiString& sideName)
{
	CoopMapInfo::makeSideName(coopIndex, sideName);
}

//-------------------------------------------------------------------------------------------------
Bool isActive()
{
	AsciiString firstSideName;
	makeSideName(1, firstSideName);
	return TheSidesList && TheSidesList->findSideInfo(firstSideName) != nullptr;
}

//-------------------------------------------------------------------------------------------------
static Int getSideIndexForSlot(const GameInfo& gameInfo, Int slotIndex)
{
	if (!isActive())
		return -1;

	if (!isControllingSlot(gameInfo.getConstSlot(slotIndex)))
		return -1;

	AsciiString sideName;
	Int numSides = 0;
	for (; numSides < MAX_SLOTS; ++numSides)
	{
		makeSideName(numSides + 1, sideName);
		if (!TheSidesList->findSideInfo(sideName))
			break;
	}

	// Same mapping as shown in the lobby. It only depends on the slots, which are identical on every
	// machine, so all clients agree on it.
	return CoopLobby::getSideIndexForSlot(gameInfo, slotIndex, numSides);
}

//-------------------------------------------------------------------------------------------------
Bool getSideNameForSlot(const GameInfo& gameInfo, Int slotIndex, AsciiString& sideName)
{
	const Int sideIndex = getSideIndexForSlot(gameInfo, slotIndex);
	if (sideIndex < 0)
		return FALSE;

	makeSideName(sideIndex + 1, sideName);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool assignSlotToSide(const GameInfo& gameInfo, Int slotIndex)
{
	AsciiString sideName;
	if (!getSideNameForSlot(gameInfo, slotIndex, sideName))
		return FALSE;

	const GameSlot* slot = gameInfo.getConstSlot(slotIndex);
	Dict* d = TheSidesList->findSideInfo(sideName)->getDict();

	d->setBool(TheKey_playerIsHuman, slot->isHuman());
	d->setUnicodeString(TheKey_playerDisplayName, slot->getName());
	d->setBool(TheKey_multiplayerIsLocal, slot->isHuman() && slotIndex == gameInfo.getLocalSlotNum());

	if (CoopLobby::isFactionChoiceAllowed(gameInfo, *slot, getSideIndexForSlot(gameInfo, slotIndex)))
	{
		if (const PlayerTemplate* faction = ThePlayerTemplateStore->getNthPlayerTemplate(slot->getPlayerTemplate()))
			d->setAsciiString(TheKey_playerFaction, KEYNAME(faction->getNameKey()));
	}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool getStartWaypointNames(const GameInfo& gameInfo, Int slotIndex, AsciiString& startName, AsciiString& rallyName)
{
	const Int sideIndex = getSideIndexForSlot(gameInfo, slotIndex);
	if (sideIndex < 0)
		return FALSE;

	// TheSuperHackers @feature AdrianeYves 24/12/2026 A computer player with the skirmish AI starts at Coop_Player_AI_N.
	if (CoopAllyAI::getStartWaypointNames(sideIndex, startName, rallyName))
		return TRUE;

	AsciiString start;
	AsciiString rally;
	CoopMapInfo::makeStartWaypointNames(sideIndex + 1, start, rally);
	for (Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
	{
		if (way->getName() == start)
		{
			startName = start;
			rallyName = rally;
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void markEmptySides(const GameInfo& gameInfo)
{
	AsciiString sideName;
	AsciiString slotSideName;

	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		makeSideName(coopIndex, sideName);
		SidesInfo* side = TheSidesList->findSideInfo(sideName);
		if (!side)
			break;

		Bool isControlled = FALSE;
		for (Int i = 0; i < MAX_SLOTS && !isControlled; ++i)
			isControlled = getSideNameForSlot(gameInfo, i, slotSideName) && slotSideName == sideName;

		// Script conditions count start positions from 1, so this one is position 0 for them.
		if (!isControlled)
			side->getDict()->setInt(TheKey_multiplayerStartIndex, -1);
	}
}

//-------------------------------------------------------------------------------------------------
void applyOptions(GameInfo& gameInfo)
{
	// Also for other maps, so that nothing is left of the previous game.
	CoopAllyAI::prepare(gameInfo);

	if (!isActive())
		return;

	const CoopOptions& options = gameInfo.getCoopOptions();

	TheScriptEngine->setGlobalDifficulty(options.difficulty);

	// The amount that is still selected in the hidden control must not have an effect. It is only
	// replaced now, so that the lobby remembers it for other maps.
	if (options.isCashLocked)
		gameInfo.setStartingCash(TheGlobalData->m_defaultStartingCash);

	CoopEnemyScaling::applyToMap(gameInfo);
	CoopDebug::reset();
}

//-------------------------------------------------------------------------------------------------
static Player* findCoopPlayer(Int coopIndex)
{
	AsciiString sideName;
	makeSideName(coopIndex, sideName);
	return ThePlayerList->findPlayerWithNameKey(NAMEKEY(sideName));
}

//-------------------------------------------------------------------------------------------------
static Bool isHumanInGame(Player& player)
{
	return player.getPlayerType() == PLAYER_HUMAN && player.isPlayerActive() && player.getMpStartIndex() >= 0;
}

//-------------------------------------------------------------------------------------------------
void shareMoney(const GameInfo& gameInfo)
{
	if (!isActive() || !gameInfo.getCoopOptions().isMoneyShared)
		return;

	// Computer players keep their own money, so that they can not spend what the humans save.
	Player* firstPlayer = nullptr;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		Player* player = findCoopPlayer(coopIndex);
		if (!player)
			break;
		if (!isHumanInGame(*player))
			continue;
		if (firstPlayer)
			player->getMoney()->joinPool(*firstPlayer->getMoney());
		else
			firstPlayer = player;
	}
}

//-------------------------------------------------------------------------------------------------
// Taken once when the game starts and kept when players leave, so that a bonus is always taken away
// from the same players that got it.
static Player* s_techPlayers[MAX_PLAYER_COUNT];
static Int s_numTechPlayers = 0;

void shareTechBonuses(const GameInfo* gameInfo)
{
	s_numTechPlayers = 0;
	if (!gameInfo || !isActive() || !gameInfo->getCoopOptions().isTechShared)
		return;

	// Computer players keep their own bonuses.
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS && s_numTechPlayers < MAX_PLAYER_COUNT; ++coopIndex)
	{
		Player* player = findCoopPlayer(coopIndex);
		if (!player)
			break;
		if (isHumanInGame(*player))
			s_techPlayers[s_numTechPlayers++] = player;
	}
	if (s_numTechPlayers < 2)
		s_numTechPlayers = 0;
}

//-------------------------------------------------------------------------------------------------
Int getTechBonusPlayers(const Object* building, Player* owner, Player** players)
{
	if (!owner)
		return 0;

	Bool isShared = FALSE;
	if (building && building->isKindOf(KINDOF_TECH_BUILDING))
	{
		for (Int i = 0; i < s_numTechPlayers; ++i)
		{
			if (s_techPlayers[i] == owner)
				isShared = TRUE;
		}
	}
	if (!isShared)
	{
		players[0] = owner;
		return 1;
	}

	for (Int i = 0; i < s_numTechPlayers; ++i)
		players[i] = s_techPlayers[i];
	return s_numTechPlayers;
}

//-------------------------------------------------------------------------------------------------
Bool shouldCreateMapObjects(Player* owner)
{
	if (!TheGameInfo || !owner || !isActive())
		return TRUE;

	const Int mask = TheGameInfo->getCoopOptions().removeIfEmptyMask;
	if (mask == 0 || owner->getMpStartIndex() >= 0)	// See markEmptySides.
		return TRUE;

	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		if ((mask & (1 << (coopIndex - 1))) != 0 && owner == findCoopPlayer(coopIndex))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// The first player that can still give orders. This is the host, unless it is the host who leaves.
static Player* findHeir(const Player& leavingPlayer)
{
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		Player* player = findCoopPlayer(coopIndex);
		if (!player)
			break;
		if (player != &leavingPlayer && isHumanInGame(*player))
			return player;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
static void failMission()
{
	CoopVote::reset();	// A vote could pause the game or cover the defeat window.
	ScriptAction* action = newInstance(ScriptAction)(ScriptAction::DEFEAT);
	TheScriptEngine->friend_executeAction(action, nullptr);
	deleteInstance(action);

	// The regular time is too short to read why.
	TheScriptEngine->setEndGameTimer(CoopPopup::DURATION_FRAMES);
}

//-------------------------------------------------------------------------------------------------
Bool onPlayerLeft(Player& player)
{
	if (!TheGameInfo || !isActive() || !KEYNAME(player.getPlayerNameKey()).startsWith("CoopPlayer"))
		return FALSE;

	// Players who surrender can quit later, which has no further effect.
	if (!player.isPlayerActive())
		return TRUE;

	const Bool isHost = &player == findCoopPlayer(1);
	const Bool isMissionFailed = isHost && TheGameInfo->getCoopOptions().onHostLeave == CoopOptions::ON_HOST_LEAVE_DEFEAT;
	Player* heir = findHeir(player);
	if (heir)
		heir->transferAssetsFromThat(&player);
	player.killPlayer();	// also destroys what does not transfer, such as beacons

	// The players can leave without harm while the victory or defeat is already shown.
	if (TheScriptEngine->isGameEnding())
		return TRUE;

	if (isMissionFailed)
		failMission();

	UnicodeString text = player.getPlayerDisplayName();
	if (isMissionFailed)
	{
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopHostLeft", L" has left.\nThe mission has failed."));
	}
	else if (heir)
	{
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopPlayerLeft", L" has left.\nTheir forces now belong to "));
		text.concat(heir->getPlayerDisplayName());
	}
	else
	{
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopLastPlayerLeft", L" has left."));
	}
	CoopPopup::show(text);
	return TRUE;
}

}

#endif // ENABLE_COOP_CAMPAIGN
