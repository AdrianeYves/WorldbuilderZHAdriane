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

// CoopVoteDialog.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopVoteDialog.h"

#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameLogic/CoopVote.h"

namespace CoopVoteDialog
{

static Int s_voteID = 0;							///< the vote that the dialog is for, 0 if it is closed
static Bool s_isAnswered = FALSE;
static Bool s_isMouseForced = FALSE;	///< the mouse was hidden by a script

//-------------------------------------------------------------------------------------------------
// The window is always searched for, because the game also destroys windows on its own.
static GameWindow* findDialog()
{
	return TheWindowManager ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("CoopVote:Dialog")) : nullptr;
}

//-------------------------------------------------------------------------------------------------
static GameWindow* findBackground()
{
	return TheWindowManager ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("CoopVote:Background")) : nullptr;
}

//-------------------------------------------------------------------------------------------------
// Refuses everything that the dialog in front of it did not use.
static WindowMsgHandledType backgroundInput(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	// The players must still be able to open the menu and leave.
	if (msg == GWM_CHAR && mData1 == KEY_ESC)
		return MSG_IGNORED;
	return MSG_HANDLED;
}

//-------------------------------------------------------------------------------------------------
static WindowMsgHandledType backgroundSystem(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (msg != GWM_INPUT_FOCUS)
		return MSG_IGNORED;
	if (mData1 == TRUE)
		*(Bool*)mData2 = TRUE;
	return MSG_HANDLED;
}

//-------------------------------------------------------------------------------------------------
static void drawNothing(GameWindow* window, WinInstanceData* data)
{
}

//-------------------------------------------------------------------------------------------------
static void drawBlack(GameWindow* window, WinInstanceData* data)
{
	TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(0, 0, 0, 255));
}

//-------------------------------------------------------------------------------------------------
// Must be called before the dialog is opened, because newer windows are in front of older ones.
static void updateBackground(Bool isHidingBackground)
{
	GameWindow* background = findBackground();
	if (!background)
	{
		background = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0,
			TheDisplay->getWidth(), TheDisplay->getHeight(), backgroundSystem);
		if (!background)
			return;
		background->winSetWindowId(NAMEKEY("CoopVote:Background"));
		background->winSetInputFunc(backgroundInput);
		background->winSetDrawFunc(isHidingBackground ? drawBlack : drawNothing);
	}

	// Takes the keys as well, unless something like the menu has the focus.
	if (!TheWindowManager->winGetFocus())
		TheWindowManager->winSetFocus(background);
}

//-------------------------------------------------------------------------------------------------
static void hideButton(GameWindow* dialog, NameKeyType buttonID)
{
	if (GameWindow* button = TheWindowManager->winGetWindowFromId(dialog, buttonID))
		button->winHide(TRUE);
}

//-------------------------------------------------------------------------------------------------
static void restoreMouse()
{
	if (s_isMouseForced && TheMouse && TheInGameUI)
		TheMouse->setVisibility(TheInGameUI->getInputEnabled());
	s_isMouseForced = FALSE;
}

//-------------------------------------------------------------------------------------------------
static void onYes()
{
	s_isAnswered = TRUE;
	CoopVote::sendVote(s_voteID, TRUE);
}

//-------------------------------------------------------------------------------------------------
static void onNo()
{
	s_isAnswered = TRUE;
	CoopVote::sendVote(s_voteID, FALSE);
}

//-------------------------------------------------------------------------------------------------
static UnicodeString makeText(const AsciiString& question, Int numYes, Int numVoters, Int secondsLeft)
{
	Bool exists = FALSE;
	UnicodeString text = TheGameText->fetch(question, &exists);
	if (!exists)
		text.translate(question);

	if (numVoters > 1)
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:CoopVoteCount", L"\n\nEveryone must agree: %d/%d", numYes, numVoters));
	if (secondsLeft > 0)
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:CoopVoteTime", L"\nTime left: %d", secondsLeft));
	return text;
}

//-------------------------------------------------------------------------------------------------
static GameWindow* open(const UnicodeString& text)
{
	GameWindow* dialog = MessageBoxYesNo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopVoteTitle", L"VOTE"), text, onYes, onNo);
	if (!dialog)
		return nullptr;

	dialog->winSetWindowId(NAMEKEY("CoopVote:Dialog"));

	// Message boxes block everything else. The players must be able to play on.
	TheWindowManager->winUnsetModal(dialog);
	TheWindowManager->winSetFocus(nullptr);
	return dialog;
}

//-------------------------------------------------------------------------------------------------
void show(Int voteID, const AsciiString& question, Int numYes, Int numVoters, Int secondsLeft,
	Bool isBlockingInput, Bool isHidingBackground)
{
	const Bool hasBackground = isBlockingInput || isHidingBackground;
	if (s_voteID != voteID)
	{
		close();
		s_voteID = voteID;
	}
	if (s_isAnswered)
	{
		restoreMouse();
		if (!hasBackground)
			return;
	}
	if (hasBackground)
		updateBackground(isHidingBackground);

	const UnicodeString text = makeText(question, numYes, numVoters, secondsLeft);
	GameWindow* dialog = findDialog();
	if (!dialog)
	{
		dialog = open(text);
		if (!dialog)
			return;
		if (s_isAnswered)
		{
			hideButton(dialog, NAMEKEY("MessageBox.wnd:ButtonYes"));
			hideButton(dialog, NAMEKEY("MessageBox.wnd:ButtonNo"));
		}
	}

	GameWindow* message = TheWindowManager->winGetWindowFromId(dialog, NAMEKEY("MessageBox.wnd:StaticTextMessage"));
	if (message && GadgetStaticTextGetText(message).compare(text) != 0)
		GadgetStaticTextSetText(message, text);

	// Scripts that disable the input for a cinematic also hide the mouse.
	if (!s_isAnswered && !TheInGameUI->getInputEnabled())
	{
		TheMouse->setVisibility(TRUE);
		s_isMouseForced = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void close()
{
	if (s_voteID == 0)
		return;

	if (GameWindow* dialog = findDialog())
		TheWindowManager->winDestroy(dialog);
	if (GameWindow* background = findBackground())
		TheWindowManager->winDestroy(background);
	restoreMouse();
	s_voteID = 0;
	s_isAnswered = FALSE;
}

}

#endif // ENABLE_COOP_CAMPAIGN
