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

// CoopMapCategory.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopMapCategory.h"

#include "Common/NameKeyGenerator.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetRadioButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"

namespace CoopMapCategory
{

static const char* const BUTTON_NAME = "CoopLobby:RadioButtonCoopMaps";
static const Int BUTTON_COUNT = 3;

//-------------------------------------------------------------------------------------------------
static void copyLook(GameWindow* source, WinInstanceData& target)
{
	const WinInstanceData& sourceData = *source->winGetInstanceData();
	target.init();
	target.m_style = sourceData.m_style;
	target.m_font = sourceData.m_font;
	target.m_enabledText = sourceData.m_enabledText;
	target.m_disabledText = sourceData.m_disabledText;
	target.m_hiliteText = sourceData.m_hiliteText;
	for (Int i = 0; i < MAX_DRAW_DATA; ++i)
	{
		target.m_enabledDrawData[i] = sourceData.m_enabledDrawData[i];
		target.m_disabledDrawData[i] = sourceData.m_disabledDrawData[i];
		target.m_hiliteDrawData[i] = sourceData.m_hiliteDrawData[i];
	}
}

//-------------------------------------------------------------------------------------------------
void createButton(GameWindow* officialButton, GameWindow* unofficialButton)
{
	if (!officialButton || !unofficialButton)
		return;

	// Share the row of the two buttons between the three buttons.
	Int left, top, right, unused, width, height;
	officialButton->winGetPosition(&left, &top);
	officialButton->winGetSize(&width, &height);
	unofficialButton->winGetPosition(&right, &unused);
	const Int gap = std::max(0, (right - left - width) / 2);
	unofficialButton->winGetSize(&width, &unused);
	right += width;
	width = (right - left - gap * (BUTTON_COUNT - 1)) / BUTTON_COUNT;

	WinInstanceData instData;
	copyLook(unofficialButton, instData);

	// Takes over the radio button group as well, so that only one of the three can be selected.
	RadioButtonData radioData = *(const RadioButtonData*)unofficialButton->winGetUserData();

	GameWindow* button = TheWindowManager->gogoGadgetRadioButton(unofficialButton->winGetParent(),
		unofficialButton->winGetStatus(), left + (width + gap) * 2, top, width, height,
		&instData, &radioData, instData.m_font, FALSE);
	if (!button)
		return;

	button->winSetWindowId(TheNameKeyGenerator->nameToKey(BUTTON_NAME));
	GadgetRadioSetText(button, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopMaps", L"Unofficial: Coop"));

	officialButton->winSetSize(width, height);
	unofficialButton->winSetPosition(left + width + gap, top);
	unofficialButton->winSetSize(width, height);
}

//-------------------------------------------------------------------------------------------------
void selectButton(GameWindow* parent)
{
	GadgetRadioSetSelection(TheWindowManager->winGetWindowFromId(parent, TheNameKeyGenerator->nameToKey(BUTTON_NAME)), FALSE);
}

//-------------------------------------------------------------------------------------------------
Bool isButton(GameWindow* control)
{
	return control->winGetWindowId() == (Int)TheNameKeyGenerator->nameToKey(BUTTON_NAME);
}

//-------------------------------------------------------------------------------------------------
void populate(GameWindow* mapList, const AsciiString& mapToSelect)
{
	populateMapListbox(mapList, FALSE, TRUE, mapToSelect, COOP_MAP_FILTER_ONLY_COOP);
}

}

#endif // ENABLE_COOP_CAMPAIGN
