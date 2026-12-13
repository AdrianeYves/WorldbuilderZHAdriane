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

#include "GameLogic/CoopCampaign.h"

#include "Common/Dict.h"
#include "Common/GlobalData.h"
#include "GameClient/CoopMapInfo.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/CoopDebug.h"
#include "GameLogic/CoopEnemyScaling.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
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
Bool getSideNameForSlot(const GameInfo& gameInfo, Int slotIndex, AsciiString& sideName)
{
	if (!isActive())
		return FALSE;

	if (!isControllingSlot(gameInfo.getConstSlot(slotIndex)))
		return FALSE;

	Int numSides = 0;
	for (; numSides < MAX_SLOTS; ++numSides)
	{
		makeSideName(numSides + 1, sideName);
		if (!TheSidesList->findSideInfo(sideName))
			break;
	}

	// Same mapping as shown in the lobby. It only depends on the slots, which are identical on every
	// machine, so all clients agree on it.
	const Int sideIndex = CoopLobby::getSideIndexForSlot(gameInfo, slotIndex, numSides);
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

	return TRUE;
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

}
