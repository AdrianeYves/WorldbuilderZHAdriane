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

// CoopLobby.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameNetwork/CoopLobby.h"

#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameNetwork/GameInfo.h"
#if RTS_ZEROHOUR
#include "GameClient/CoopCampaignFile.h"
#endif

namespace CoopLobby
{

static const Color UNAVAILABLE_TEXT_COLOR = GameMakeColor(110, 110, 110, 255);

// TRUE while the player combo boxes are in the state that a coop map requires.
static Bool s_playerCombosLocked = FALSE;

// What the color combo box of each slot shows instead of the name of a color.
struct ColorBox
{
	GameWindow* editBox;	///< only compared, because the game destroys the window with its menu
	GameWinDrawFunc originalDraw;
	Color color;
};
static ColorBox s_colorBoxes[MAX_SLOTS];

//-------------------------------------------------------------------------------------------------
static Bool isControllingSlot(const GameSlot* slot)
{
	return slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER;
}

//-------------------------------------------------------------------------------------------------
Int getSideIndexForSlot(const GameInfo& game, Int slotIndex, Int numSides)
{
	const Bool hasOwnSide = slotIndex < numSides;
	if (hasOwnSide && isControllingSlot(game.getConstSlot(slotIndex)))
		return slotIndex;

	// Players in slots beyond the last side, in slot order, take the free sides, in side order.
	Int numExtraPlayers = 0;
	Int extraPlayerRank = -1;
	for (Int i = numSides; i < MAX_SLOTS; ++i)
	{
		if (!isControllingSlot(game.getConstSlot(i)))
			continue;
		if (i == slotIndex)
			extraPlayerRank = numExtraPlayers;
		++numExtraPlayers;
	}

	if (!hasOwnSide && extraPlayerRank < 0)
		return -1;

	Int freeSideRank = 0;
	for (Int i = 0; i < numSides; ++i)
	{
		if (isControllingSlot(game.getConstSlot(i)))
			continue;
		if (i == slotIndex)
			return freeSideRank < numExtraPlayers ? -1 : i;
		if (freeSideRank == extraPlayerRank)
			return i;
		++freeSideRank;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
Bool isFactionChoiceAllowed(const GameInfo& game, const GameSlot& slot, Int sideIndex)
{
	if (!slot.isHuman())
		return FALSE;
	const CoopMapInfo::SideInfo* side = CoopMapInfo::getSide(game.getMap(), sideIndex);
	return side && side->hasStartWaypoint;
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @feature AdrianeYves 26/12/2026 Computer players must be allowed for each slot.
// They only ever sit in slots that own a side, so slot N is CoopPlayerN here.
Bool isAIAllowed(const GameInfo& game, Int slotIndex)
{
	return (game.getCoopOptions().allowAIMask & (1 << slotIndex)) != 0;
}

//-------------------------------------------------------------------------------------------------
static const PlayerTemplate* findFaction(const CoopMapInfo::SideInfo& side)
{
	// Also resolves the outdated faction names that the original campaign maps use.
	return ThePlayerTemplateStore->findPlayerTemplate(TheNameKeyGenerator->nameToKey(side.faction));
}

//-------------------------------------------------------------------------------------------------
static Int findFactionIndex(const PlayerTemplate* faction)
{
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		if (faction && ThePlayerTemplateStore->getNthPlayerTemplate(i) == faction)
			return i;
	}
	return PLAYERTEMPLATE_RANDOM;
}

//-------------------------------------------------------------------------------------------------
// The faction that the player chose, or the one of the map. Random stands for the one of the map, so
// that it is the default and can always be selected again, even if the combo box does not list it.
static const PlayerTemplate* findFactionForSlot(const GameInfo& game, const GameSlot& slot, const CoopMapInfo::SideInfo& side, Int sideIndex)
{
	const PlayerTemplate* chosen = nullptr;
	if (isFactionChoiceAllowed(game, slot, sideIndex))
		chosen = ThePlayerTemplateStore->getNthPlayerTemplate(slot.getPlayerTemplate());
	return chosen ? chosen : findFaction(side);
}

//-------------------------------------------------------------------------------------------------
static RGBColor getSideColor(const CoopMapInfo::SideInfo& side, const PlayerTemplate* faction)
{
	RGBColor color;
	color.setFromInt(0xffffff);
	if (side.hasColor)
		color.setFromInt(side.color);
	else if (faction)
		color = *faction->getPreferredColor();
	return color;
}

//-------------------------------------------------------------------------------------------------
// The lobby can only store one of the multiplayer colors, but a map can use any color.
static Int findNearestColorIndex(const RGBColor& color)
{
	Int nearest = -1;
	Real nearestDistance = 0.0f;
	for (Int i = 0; i < TheMultiplayerSettings->getNumColors(); ++i)
	{
		const RGBColor other = TheMultiplayerSettings->getColor(i)->getRGBValue();
		const Real r = other.red - color.red;
		const Real g = other.green - color.green;
		const Real b = other.blue - color.blue;
		const Real distance = r * r + g * g + b * b;
		if (nearest < 0 || distance < nearestDistance)
		{
			nearest = i;
			nearestDistance = distance;
		}
	}
	return nearest;
}

//-------------------------------------------------------------------------------------------------
static void enforceOptions(GameInfo* game, Bool isCoopMap)
{
	CoopOptions options;
#if RTS_ZEROHOUR
	if (isCoopMap)
	{
		options.difficulty = game->getCoopOptions().difficulty;
		CoopCampaignFile::loadOptions(game->getMap(), options);
	}
#endif
	game->setCoopOptions(options);
}

//-------------------------------------------------------------------------------------------------
void enforceSlots(GameInfo* game)
{
	if (!game || !game->isInGame() || game->isGameInProgress() || !game->amIHost())
		return;

	const Int numSides = CoopMapInfo::getNumSides(game->getMap());
	enforceOptions(game, numSides > 0);
	if (numSides == 0)
		return;

	Int i = 0;
	for (; i < MAX_SLOTS; ++i)
	{
		GameSlot* slot = game->getSlot(i);
		if (slot->isHuman())
		{
			// There is no side to give to an observer, so everybody plays.
			if (slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
				slot->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
		}
		else if (i >= numSides && slot->getState() != SLOT_CLOSED)
		{
			slot->setState(SLOT_CLOSED);
		}
		else if (slot->isAI() && !isAIAllowed(*game, i))
		{
			slot->setState(SLOT_OPEN);
		}
	}

	for (i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot* slot = game->getSlot(i);
		const Int sideIndex = getSideIndexForSlot(*game, i, numSides);
		const CoopMapInfo::SideInfo* side = CoopMapInfo::getSide(game->getMap(), sideIndex);
		if (!slot->isOccupied())
		{
			if (!side && slot->getState() != SLOT_CLOSED)
				slot->setState(SLOT_CLOSED);
			continue;
		}

		if (side)
		{
			const PlayerTemplate* faction = findFactionForSlot(*game, *slot, *side, sideIndex);
			slot->setPlayerTemplate(findFactionIndex(faction));
			slot->setColor(findNearestColorIndex(getSideColor(*side, faction)));
		}
		slot->setTeamNumber(-1);
		slot->setStartPos(-1);
	}
}

//-------------------------------------------------------------------------------------------------
Bool isMapTransferAllowed(const GameInfo& game)
{
	return CoopMapInfo::getNumSides(game.getMap()) == 0 && game.getCoopOptions().isDefault();
}

//-------------------------------------------------------------------------------------------------
Bool isPlayerMissingMap(const GameInfo& game, UnicodeString& text)
{
	if (isMapTransferAllowed(game))
		return FALSE;

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot* slot = game.getConstSlot(i);
		if (slot->isHuman() && !slot->hasMap())
		{
			// Must fit into a chat message.
			text = slot->getName();
			text.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopPlayerNoMap",
				L" needs the same map files as the host. Coop maps are not transferred."));
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static void disableCombo(GameWindow* combo)
{
	if (!combo)
		return;
	if (combo->winGetEnabled())
		GadgetComboBoxHideList(combo);
	combo->winEnable(FALSE);
}

//-------------------------------------------------------------------------------------------------
void lockSlotControls(GameInfo* game, GameWindow* comboColor[], GameWindow* comboPlayerTemplate[],
	GameWindow* comboTeam[], GameWindow* buttonMapStartPosition[])
{
	if (!game)
		return;

	const Int numSides = CoopMapInfo::getNumSides(game->getMap());
	if (numSides == 0)
		return;

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		disableCombo(comboColor[i]);
		if (!isFactionChoiceAllowed(*game, *game->getConstSlot(i), getSideIndexForSlot(*game, i, numSides)))
			disableCombo(comboPlayerTemplate[i]);
		disableCombo(comboTeam[i]);
		if (buttonMapStartPosition[i])
			buttonMapStartPosition[i]->winEnable(FALSE);
	}
}

//-------------------------------------------------------------------------------------------------
// The next selection made in the combo box replaces both the text and the color again.
static void showDisabledText(GameWindow* combo, Color color, const UnicodeString* text = nullptr)
{
	if (!combo)
		return;
	if (text)
		GadgetComboBoxSetText(combo, *text);
	if (GameWindow* editBox = GadgetComboBoxGetEditBox(combo))
		editBox->winSetDisabledTextColors(color, editBox->winGetDisabledTextBorderColor());
}

//-------------------------------------------------------------------------------------------------
static void drawColorBox(GameWindow* window, WinInstanceData* data)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const ColorBox& box = s_colorBoxes[i];
		if (box.editBox != window)
			continue;

		// The frame of the combo box stays visible around the color.
		if (box.originalDraw)
			box.originalDraw(window, data);

		Int x, y, width, height;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&width, &height);
		const Int margin = std::max(3, height / 5);
		if (width <= 2 * margin || height <= 2 * margin)
			return;
		TheWindowManager->winFillRect(box.color, 1.0f, x + margin, y + margin, x + width - margin, y + height - margin);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
// The names of the multiplayer colors do not apply, because a map can use any color.
static void showColorBox(Int slotIndex, GameWindow* combo, Color color)
{
	GameWindow* editBox = combo ? GadgetComboBoxGetEditBox(combo) : nullptr;
	if (!editBox)
		return;

	ColorBox& box = s_colorBoxes[slotIndex];
	if (editBox->winGetDrawFunc() != drawColorBox)
	{
		box.originalDraw = editBox->winGetDrawFunc();
		editBox->winSetDrawFunc(drawColorBox);
	}
	box.editBox = editBox;
	box.color = color;
	GadgetComboBoxSetText(combo, UnicodeString::TheEmptyString);
}

//-------------------------------------------------------------------------------------------------
static void hideColorBox(Int slotIndex, GameWindow* combo)
{
	GameWindow* editBox = combo ? GadgetComboBoxGetEditBox(combo) : nullptr;
	if (editBox && editBox->winGetDrawFunc() == drawColorBox)
		editBox->winSetDrawFunc(s_colorBoxes[slotIndex].originalDraw);
	s_colorBoxes[slotIndex].editBox = nullptr;
}

//-------------------------------------------------------------------------------------------------
static UnicodeString getFactionText(const PlayerTemplate* faction)
{
	if (!faction)
		return TheGameText->fetch("GUI:Random");

	AsciiString label;
	label.format("SIDE:%s", faction->getSide().str());
	Bool exists = FALSE;
	const UnicodeString text = TheGameText->fetch(label, &exists);
	return exists ? text : faction->getDisplayName();
}

//-------------------------------------------------------------------------------------------------
// The position of an entry in the list is the SlotState that it selects. The computer players are the last
// entries, so the others keep their positions without them.
static void updatePlayerList(const GameSlot& slot, GameWindow* combo, Bool isAIAllowed)
{
	const Int length = GadgetComboBoxGetLength(combo);
	const Bool hasAI = length > SLOT_EASY_AI;
	if (length < SLOT_EASY_AI || hasAI == isAIAllowed)
		return;

	static const char* const labels[] = { "GUI:Open", "GUI:Closed", "GUI:EasyAI", "GUI:MediumAI", "GUI:HardAI" };
	static_assert(ARRAY_SIZE(labels) == SLOT_PLAYER, "Incorrect array size");
	const Int count = isAIAllowed ? SLOT_PLAYER : SLOT_EASY_AI;

	GadgetComboBoxHideList(combo);
	GadgetComboBoxReset(combo);
	for (Int i = 0; i < count; ++i)
		GadgetComboBoxAddEntry(combo, TheGameText->fetch(labels[i]), GameMakeColor(255, 255, 255, 255));

	// Selecting an entry would remove a human player from the slot.
	if (slot.isHuman())
		GadgetComboBoxSetText(combo, slot.getName());
	else
		GadgetComboBoxSetSelectedPos(combo, slot.getState(), TRUE);
}

//-------------------------------------------------------------------------------------------------
void updateSlotDisplay(GameInfo* game, GameWindow* comboPlayer[], GameWindow* comboColor[],
	GameWindow* comboPlayerTemplate[], GameWindow* comboTeam[])
{
	if (!game)
		return;

	const Int numSides = CoopMapInfo::getNumSides(game->getMap());
	const Bool isHost = game->amIHost();
	const Bool wasLocked = s_playerCombosLocked;
	s_playerCombosLocked = isHost && numSides > 0;

	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot* slot = game->getConstSlot(i);
		const CoopMapInfo::SideInfo* side = nullptr;
		Int sideIndex = -1;
		if (numSides > 0)
		{
			sideIndex = getSideIndexForSlot(*game, i, numSides);
			side = CoopMapInfo::getSide(game->getMap(), sideIndex);
		}

		// Slot 0 is the host, who never has a usable player combo box. Slots of human players stay
		// enabled, so that the host can still remove them.
		if (i > 0 && isHost && comboPlayer[i] && (numSides > 0 || wasLocked))
		{
			updatePlayerList(*slot, comboPlayer[i], numSides == 0 || isAIAllowed(*game, i));
			if (numSides == 0 || side || slot->isHuman())
				comboPlayer[i]->winEnable(TRUE);
			else
				disableCombo(comboPlayer[i]);
		}

		if (!side)
			hideColorBox(i, comboColor[i]);

		if (numSides == 0)
			continue;

		if (side)
		{
			const PlayerTemplate* faction = findFactionForSlot(*game, *slot, *side, sideIndex);
			const UnicodeString factionText = getFactionText(faction);
			showDisabledText(comboPlayerTemplate[i], GameMakeColor(255, 255, 255, 255), &factionText);

			showColorBox(i, comboColor[i], getSideColor(*side, faction).getAsInt() | 0xff000000);
		}
		else if (!slot->isHuman())
		{
			showDisabledText(comboPlayer[i], UNAVAILABLE_TEXT_COLOR);
			showDisabledText(comboColor[i], UNAVAILABLE_TEXT_COLOR);
			showDisabledText(comboPlayerTemplate[i], UNAVAILABLE_TEXT_COLOR);
		}
		showDisabledText(comboTeam[i], UNAVAILABLE_TEXT_COLOR);
	}
}

//-------------------------------------------------------------------------------------------------
// The label has no name, but it is next to the combo box.
GameWindow* findCashLabel(GameWindow* comboStartingCash)
{
	GameWindow* parent = comboStartingCash->winGetParent();
	GameWindow* window = parent ? parent->winGetChild() : nullptr;
	while (window && window->winGetInstanceData()->m_textLabelString.compareNoCase("GUI:StartingMoney") != 0)
		window = window->winGetNext();
	return window;
}

//-------------------------------------------------------------------------------------------------
void updateCashDisplay(const GameInfo* game, GameWindow* comboStartingCash)
{
	if (!game || !comboStartingCash)
		return;

	const Bool isHidden = game->getCoopOptions().isCashLocked;
	if (comboStartingCash->winIsHidden() == isHidden)
		return;

	if (isHidden)
		GadgetComboBoxHideList(comboStartingCash);
	comboStartingCash->winHide(isHidden);
	if (GameWindow* label = findCashLabel(comboStartingCash))
		label->winHide(isHidden);
}

}

#endif // ENABLE_COOP_CAMPAIGN
