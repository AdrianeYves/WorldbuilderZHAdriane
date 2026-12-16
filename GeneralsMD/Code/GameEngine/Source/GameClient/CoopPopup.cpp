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

// CoopPopup.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopPopup.h"

#include "Common/NameKeyGenerator.h"
#include "Common/UnicodeString.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameLogic/GameLogic.h"

namespace CoopPopup
{

static UnsignedInt s_endFrame = 0;	///< 0 if the popup is closed

//-------------------------------------------------------------------------------------------------
// The window is always searched for, because the game also destroys windows on its own.
static GameWindow* findPopup()
{
	return TheWindowManager ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("CoopPopup:Popup")) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void show(const UnicodeString& text)
{
	close();

	GameWindow* popup = TheWindowManager->winCreateFromScript("Menus/CRCMismatch.wnd");
	if (!popup)
		return;

	// Needs another name, so that it is never taken for the real mismatch message.
	popup->winSetWindowId(NAMEKEY("CoopPopup:Popup"));
	popup->winSetStatus(WIN_STATUS_NO_INPUT);
	if (GameWindow* textWindow = popup->winGetChild())
	{
		textWindow->winSetStatus(WIN_STATUS_NO_INPUT);
		GadgetStaticTextSetText(textWindow, text);
	}
	s_endFrame = TheGameLogic->getFrame() + DURATION_FRAMES;
}

//-------------------------------------------------------------------------------------------------
void update()
{
	if (s_endFrame != 0 && TheGameLogic->getFrame() >= s_endFrame)
		close();
}

//-------------------------------------------------------------------------------------------------
void close()
{
	if (s_endFrame == 0)
		return;

	s_endFrame = 0;
	if (GameWindow* popup = findPopup())
		TheWindowManager->winDestroy(popup);
}

}

#endif // ENABLE_COOP_CAMPAIGN
