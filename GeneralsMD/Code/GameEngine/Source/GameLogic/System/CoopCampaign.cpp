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
#include "Common/WellKnownKeys.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/GameInfo.h"

namespace CoopCampaign
{

static const char* const FIRST_COOP_SIDE_NAME = "CoopPlayer1";

//-------------------------------------------------------------------------------------------------
static Bool isControllingSlot(const GameSlot* slot)
{
	return slot && slot->isOccupied() && slot->isHuman() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
}

//-------------------------------------------------------------------------------------------------
static void makeSideName(Int coopIndex, AsciiString& sideName)
{
	sideName.format("CoopPlayer%d", coopIndex);
}

//-------------------------------------------------------------------------------------------------
Bool isActive()
{
	return TheSidesList && TheSidesList->findSideInfo(FIRST_COOP_SIDE_NAME) != nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool getSideNameForSlot(const GameInfo& gameInfo, Int slotIndex, AsciiString& sideName)
{
	if (!isActive())
		return FALSE;

	// The Nth controlling slot (in slot order) takes CoopPlayerN. Slot order is identical on every
	// machine, so all clients agree on the mapping.
	Int coopIndex = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!isControllingSlot(gameInfo.getConstSlot(i)))
			continue;

		++coopIndex;
		if (i == slotIndex)
		{
			makeSideName(coopIndex, sideName);
			return TheSidesList->findSideInfo(sideName) != nullptr;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool applyLobbySlots(const GameInfo& gameInfo, Int& localSlot)
{
	if (!isActive())
		return FALSE;

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		AsciiString sideName;
		if (!getSideNameForSlot(gameInfo, i, sideName))
			continue;

		const GameSlot* slot = gameInfo.getConstSlot(i);
		Dict* d = TheSidesList->findSideInfo(sideName)->getDict();

		d->setBool(TheKey_playerIsHuman, TRUE);
		d->setUnicodeString(TheKey_playerDisplayName, slot->getName());

		if (i == gameInfo.getLocalSlotNum())
		{
			d->setBool(TheKey_multiplayerIsLocal, TRUE);
			localSlot = i;
		}
	}

	return TRUE;
}

}
