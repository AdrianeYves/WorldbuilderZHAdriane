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

// CoopDifficultySelector.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameNetwork/CoopDifficultySelector.h"

#include "Common/NameKeyGenerator.h"
#include "Common/UserPreferences.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameNetwork/CoopLobby.h"
#include "GameNetwork/GameInfo.h"

namespace CoopDifficultySelector
{

static const char* const COMBO_NAME = "CoopLobby:ComboBoxDifficulty";
static const char* const LABEL_NAME = "CoopLobby:StaticTextDifficulty";
static const char* const PREFERENCE_KEY = "CoopDifficulty";

// Free space to the right of the title, in the 800x600 coordinates that the window files use.
static const Real LAYOUT_WIDTH = 800.0f;
static const Real LAYOUT_HEIGHT = 600.0f;
static const Int LABEL_X = 470;
static const Int LABEL_WIDTH = 140;
static const Int COMBO_X = 614;
static const Int COMBO_WIDTH = 128;
static const Int CONTROL_Y = 54;
static const Int CONTROL_HEIGHT = 24;

//-------------------------------------------------------------------------------------------------
static GameWindow* findWindow(const char* name)
{
	return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
}

//-------------------------------------------------------------------------------------------------
static void copyDrawData(const WinInstanceData& source, WinInstanceData& target)
{
	for (Int i = 0; i < MAX_DRAW_DATA; ++i)
	{
		target.m_enabledDrawData[i] = source.m_enabledDrawData[i];
		target.m_disabledDrawData[i] = source.m_disabledDrawData[i];
		target.m_hiliteDrawData[i] = source.m_hiliteDrawData[i];
	}
}

//-------------------------------------------------------------------------------------------------
// Both windows are the same kind of gadget, so their parts are in the same order.
static void copyLookOfParts(GameWindow* source, GameWindow* target)
{
	GameWindow* sourcePart = source->winGetChild();
	GameWindow* targetPart = target->winGetChild();
	while (sourcePart && targetPart)
	{
		copyDrawData(*sourcePart->winGetInstanceData(), *targetPart->winGetInstanceData());
		copyLookOfParts(sourcePart, targetPart);
		sourcePart = sourcePart->winGetNext();
		targetPart = targetPart->winGetNext();
	}
}

//-------------------------------------------------------------------------------------------------
static void initInstanceData(GameWindow* source, WinInstanceData& target)
{
	const WinInstanceData& sourceData = *source->winGetInstanceData();
	target.init();
	target.m_style = sourceData.m_style;
	target.m_font = sourceData.m_font;
	target.m_enabledText = sourceData.m_enabledText;
	target.m_disabledText = sourceData.m_disabledText;
	target.m_hiliteText = sourceData.m_hiliteText;
	target.m_imeCompositeText = sourceData.m_imeCompositeText;
	copyDrawData(sourceData, target);
}

//-------------------------------------------------------------------------------------------------
static IRegion2D getControlRegion(GameWindow* parent, Int x, Int width)
{
	const Real scaleX = INT_TO_REAL(TheDisplay->getWidth()) / LAYOUT_WIDTH;
	const Real scaleY = INT_TO_REAL(TheDisplay->getHeight()) / LAYOUT_HEIGHT;
	Int parentX, parentY;
	parent->winGetScreenPosition(&parentX, &parentY);

	IRegion2D region;
	region.lo.x = REAL_TO_INT(x * scaleX) - parentX;
	region.lo.y = REAL_TO_INT(CONTROL_Y * scaleY) - parentY;
	region.hi.x = region.lo.x + REAL_TO_INT(width * scaleX);
	region.hi.y = region.lo.y + REAL_TO_INT(CONTROL_HEIGHT * scaleY);
	return region;
}

//-------------------------------------------------------------------------------------------------
static void createLabel(GameWindow* cashLabel)
{
	GameWindow* parent = cashLabel->winGetParent();
	const IRegion2D region = getControlRegion(parent, LABEL_X, LABEL_WIDTH);

	WinInstanceData instData;
	initInstanceData(cashLabel, instData);
	TextData textData = *(const TextData*)cashLabel->winGetUserData();
	textData.text = nullptr;

	GameWindow* label = TheWindowManager->gogoGadgetStaticText(parent, cashLabel->winGetStatus() & ~WIN_STATUS_HIDDEN,
		region.lo.x, region.lo.y, region.width(), region.height(), &instData, &textData, instData.m_font, FALSE);
	if (!label)
		return;

	label->winSetWindowId(TheNameKeyGenerator->nameToKey(LABEL_NAME));
	GadgetStaticTextSetText(label, TheGameText->fetch("GUI:AIDifficulty"));
}

//-------------------------------------------------------------------------------------------------
static GameWindow* createCombo(GameWindow* comboStartingCash)
{
	GameWindow* parent = comboStartingCash->winGetParent();
	const IRegion2D region = getControlRegion(parent, COMBO_X, COMBO_WIDTH);

	WinInstanceData instData;
	initInstanceData(comboStartingCash, instData);

	// The combo box takes over the entry and list data. The values are those of the window files.
	ComboBoxData comboData;
	memset(&comboData, 0, sizeof(comboData));
	comboData.maxChars = 32;
	comboData.maxDisplay = DIFFICULTY_COUNT;
	comboData.entryData = NEW EntryData;
	memset(comboData.entryData, 0, sizeof(EntryData));
	comboData.entryData->maxTextLen = comboData.maxChars;
	comboData.listboxData = NEW ListboxData;
	memset(comboData.listboxData, 0, sizeof(ListboxData));
	comboData.listboxData->listLength = 10;
	comboData.listboxData->scrollBar = TRUE;
	comboData.listboxData->forceSelect = TRUE;
	comboData.listboxData->columns = 1;

	const UnsignedInt status = (comboStartingCash->winGetStatus() | WIN_STATUS_ENABLED) & ~WIN_STATUS_HIDDEN;
	GameWindow* combo = TheWindowManager->gogoGadgetComboBox(parent, status,
		region.lo.x, region.lo.y, region.width(), region.height(), &instData, &comboData, instData.m_font, FALSE);
	if (!combo)
		return nullptr;

	combo->winSetWindowId(TheNameKeyGenerator->nameToKey(COMBO_NAME));
	copyLookOfParts(comboStartingCash, combo);

	static const char* const labels[] = { "GUI:Easy", "GUI:Medium", "GUI:Hard" };
	static_assert(ARRAY_SIZE(labels) == DIFFICULTY_COUNT, "Incorrect array size");
	for (Int i = 0; i < DIFFICULTY_COUNT; ++i)
		GadgetComboBoxAddEntry(combo, TheGameText->fetch(labels[i]), combo->winGetEnabledTextColor());
	return combo;
}

//-------------------------------------------------------------------------------------------------
static void setHidden(GameWindow* window, Bool isHidden)
{
	if (window && window->winIsHidden() != isHidden)
		window->winHide(isHidden);
}

//-------------------------------------------------------------------------------------------------
void update(GameInfo* game, GameWindow* comboStartingCash)
{
	if (!game || !comboStartingCash)
		return;

	const Bool isCoopMap = CoopMapInfo::getNumSides(game->getMap()) > 0;
	GameWindow* combo = findWindow(COMBO_NAME);
	if (!combo && isCoopMap)
	{
		if (GameWindow* cashLabel = CoopLobby::findCashLabel(comboStartingCash))
			createLabel(cashLabel);
		combo = createCombo(comboStartingCash);
	}
	if (!combo)
		return;

	if (!isCoopMap && !combo->winIsHidden())
		GadgetComboBoxHideList(combo);
	setHidden(combo, !isCoopMap);
	setHidden(findWindow(LABEL_NAME), !isCoopMap);
	if (!isCoopMap)
		return;

	if (combo->winGetEnabled() != game->amIHost())
		combo->winEnable(game->amIHost());

	Int selected = -1;
	GadgetComboBoxGetSelectedPos(combo, &selected);
	if (selected != game->getCoopOptions().difficulty)
		GadgetComboBoxSetSelectedPos(combo, game->getCoopOptions().difficulty, TRUE);
}

//-------------------------------------------------------------------------------------------------
Bool handleSelection(GameWindow* control, GameInfo* game)
{
	if (!game || !game->amIHost())
		return FALSE;
	if (control->winGetWindowId() != (Int)TheNameKeyGenerator->nameToKey(COMBO_NAME))
		return FALSE;

	Int selected = -1;
	GadgetComboBoxGetSelectedPos(control, &selected);
	CoopOptions options = game->getCoopOptions();
	if (selected < 0 || selected >= DIFFICULTY_COUNT || selected == options.difficulty)
		return FALSE;

	options.difficulty = (GameDifficulty)selected;
	game->setCoopOptions(options);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void save(const GameInfo& game, UserPreferences& preferences)
{
	AsciiString value;
	value.format("%d", (Int)game.getCoopOptions().difficulty);
	preferences[PREFERENCE_KEY] = value;
}

//-------------------------------------------------------------------------------------------------
void restore(GameInfo& game, const UserPreferences& preferences)
{
	const UserPreferences::const_iterator it = preferences.find(PREFERENCE_KEY);
	const Int difficulty = it != preferences.end() ? atoi(it->second.str()) : DIFFICULTY_NORMAL;
	if (difficulty < DIFFICULTY_EASY || difficulty >= DIFFICULTY_COUNT)
		return;

	CoopOptions options = game.getCoopOptions();
	options.difficulty = (GameDifficulty)difficulty;
	game.setCoopOptions(options);
}

}

#endif // ENABLE_COOP_CAMPAIGN
