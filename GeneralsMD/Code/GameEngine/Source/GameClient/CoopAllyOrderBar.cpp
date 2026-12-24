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

// CoopAllyOrderBar.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Buttons for the orders to coop computer players.

#include "GameClient/CoopAllyOrderBar.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/Recorder.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/CoopAllyOrders.h"

namespace CoopAllyOrderBar
{

enum Button
{
	BUTTON_ATTACK,
	BUTTON_GUARD,
	BUTTON_DEFEND_BASE,
	BUTTON_FREE,
	BUTTON_COUNT
};

static const Int TEXT_MARGIN = 4;
static const Int BUTTON_GAP = 2;

static const Int DRAG_PIXELS = 4;	///< a right button that moves farther drags the camera

static const Color BAR_COLOR_BACKGROUND = GameMakeColor(0, 0, 0, 170);
static const Color BAR_COLOR_BUTTON = GameMakeColor(20, 24, 30, 230);
static const Color BAR_COLOR_BUTTON_HOVER = GameMakeColor(45, 52, 64, 235);
static const Color BAR_COLOR_BUTTON_ON = GameMakeColor(120, 50, 25, 235);
static const Color BAR_COLOR_BORDER = GameMakeColor(120, 140, 170, 255);	///< without a control bar scheme
static const Color BAR_COLOR_TEXT = GameMakeColor(255, 255, 255, 255);
static const Color BAR_COLOR_TEXT_WAIT = GameMakeColor(140, 140, 140, 255);
static const Color BAR_COLOR_WAIT = GameMakeColor(0, 0, 0, 150);	///< the part of the wait still to go
static const Color BAR_COLOR_HINT = GameMakeColor(255, 220, 120, 255);
static const Color BAR_COLOR_SHADOW = GameMakeColor(0, 0, 0, 255);

/// The order that waits for a click on the map, ORDER_FREE if none does.
static CoopAllyOrders::OrderType s_pickOrder = CoopAllyOrders::ORDER_FREE;
static IRegion2D s_buttonRegions[BUTTON_COUNT];
static IRegion2D s_region;	///< all of the bar, empty while it is not shown
static DisplayString* s_strings[BUTTON_COUNT + 1];
static GameFont* s_font = nullptr;

//-------------------------------------------------------------------------------------------------
static Bool isInside(const IRegion2D& region, const ICoord2D& pos)
{
	return pos.x >= region.lo.x && pos.x < region.hi.x && pos.y >= region.lo.y && pos.y < region.hi.y;
}

//-------------------------------------------------------------------------------------------------
static void clearRegions()
{
	s_region.lo.x = s_region.lo.y = s_region.hi.x = s_region.hi.y = 0;
	for (Int i = 0; i < BUTTON_COUNT; ++i)
		s_buttonRegions[i] = s_region;
}

//-------------------------------------------------------------------------------------------------
static GameWindow* findRadarWindow()
{
	return TheWindowManager ? TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:LeftHUD")) : nullptr;
}

//-------------------------------------------------------------------------------------------------
static Bool isShown(GameWindow* window)
{
	for (; window; window = window->winGetParent())
	{
		if (window->winIsHidden())
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// TRUE if the local player can give orders: a human on a coop side, not an observer or a replay.
static Bool canGiveOrders()
{
	if (TheRecorder && TheRecorder->isPlaybackMode())
		return FALSE;
	if (!TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || (TheShell && TheShell->isShellActive()))
		return FALSE;
	Player* local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!local || local->getPlayerType() != PLAYER_HUMAN || !local->isPlayerActive())
		return FALSE;
	AsciiString name = TheNameKeyGenerator->keyToName(local->getPlayerNameKey());
	return name.startsWith("CoopPlayer") && CoopAllyOrders::hasAllies();
}

//-------------------------------------------------------------------------------------------------
static UnicodeString getButtonText(Int button)
{
	switch (button)
	{
		case BUTTON_ATTACK: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyButtonAttack", L"Attack");
		case BUTTON_GUARD: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyButtonGuard", L"Guard");
		case BUTTON_DEFEND_BASE: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyButtonDefend", L"Defend");
		default: return TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyButtonFree", L"Free");
	}
}

//-------------------------------------------------------------------------------------------------
static void drawText(Int index, const UnicodeString& text, Int x, Int y, Int width, Color color)
{
	if (!s_strings[index])
	{
		s_strings[index] = TheDisplayStringManager->newDisplayString();
		s_strings[index]->setFont(s_font);
	}
	DisplayString* string = s_strings[index];
	if (string->getText().compare(text) != 0)
		string->setText(text);

	IRegion2D clipRegion;
	clipRegion.lo.x = x;
	clipRegion.lo.y = y;
	clipRegion.hi.x = x + width;
	clipRegion.hi.y = y + s_font->height + 2;
	string->setClipRegion(&clipRegion);
	string->draw(x, y, color, BAR_COLOR_SHADOW);
}

//-------------------------------------------------------------------------------------------------
static Bool isButtonOn(Int button)
{
	return (button == BUTTON_ATTACK && s_pickOrder == CoopAllyOrders::ORDER_ATTACK)
		|| (button == BUTTON_GUARD && s_pickOrder == CoopAllyOrders::ORDER_GUARD);
}

//-------------------------------------------------------------------------------------------------
static const ControlBarScheme* getScheme()
{
	ControlBarSchemeManager* manager = TheControlBar ? TheControlBar->getControlBarSchemeManager() : nullptr;
	return manager ? manager->getCurrentScheme() : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// Plain dark buttons for easy reading, with the border color of the faction.
static void drawButton(const ControlBarScheme* scheme, Int x, Int y, Int width, Int height, Bool isOn, Bool isHovered)
{
	TheDisplay->drawFillRect(x, y, width, height, isOn ? BAR_COLOR_BUTTON_ON : (isHovered ? BAR_COLOR_BUTTON_HOVER : BAR_COLOR_BUTTON));
	TheDisplay->drawOpenRect(x, y, width, height, 1.0f, scheme ? scheme->m_borderActionColor : BAR_COLOR_BORDER);
}

//-------------------------------------------------------------------------------------------------
static void drawPanel(const ControlBarScheme* scheme, Int x, Int y, Int width, Int height)
{
	TheDisplay->drawFillRect(x, y, width, height, BAR_COLOR_BACKGROUND);
	TheDisplay->drawOpenRect(x, y, width, height, 1.0f, scheme ? scheme->m_commandBarBorderColor : BAR_COLOR_BORDER);
}

//-------------------------------------------------------------------------------------------------
void draw()
{
	clearRegions();
	GameWindow* radar = findRadarWindow();
	if (!canGiveOrders() || !radar || !isShown(radar))
	{
		s_pickOrder = CoopAllyOrders::ORDER_FREE;
		for (Int i = 0; i < BUTTON_COUNT + 1; ++i)
		{
			if (s_strings[i])
				TheDisplayStringManager->freeDisplayString(s_strings[i]);
			s_strings[i] = nullptr;
		}
		s_font = nullptr;
		return;
	}

	if (!s_font)
		s_font = TheFontLibrary->getFont("Arial", TheGlobalLanguageData->adjustFontSize(8), FALSE);
	if (!s_font)
		return;

	// A row of buttons just above the radar, as wide as the radar.
	Int radarX, radarY, radarWidth, radarHeight;
	radar->winGetScreenPosition(&radarX, &radarY);
	radar->winGetSize(&radarWidth, &radarHeight);
	const Int buttonHeight = s_font->height + 8;
	const Int barHeight = buttonHeight + 2 * BUTTON_GAP;
	const Int barY = radarY - barHeight - TEXT_MARGIN;
	const Int buttonWidth = (radarWidth - (BUTTON_COUNT + 1) * BUTTON_GAP) / BUTTON_COUNT;

	const ControlBarScheme* scheme = getScheme();
	const UnsignedInt waitLeft = CoopAllyOrders::getCooldownFramesLeft();
	if (waitLeft > 0)
		s_pickOrder = CoopAllyOrders::ORDER_FREE;
	ICoord2D mouse;
	mouse.x = mouse.y = -1;
	if (TheMouse)
		mouse = TheMouse->getMouseStatus()->pos;

	drawPanel(scheme, radarX, barY, radarWidth, barHeight);
	s_region.lo.x = radarX;
	s_region.lo.y = barY;
	s_region.hi.x = radarX + radarWidth;
	s_region.hi.y = barY + barHeight;

	for (Int i = 0; i < BUTTON_COUNT; ++i)
	{
		const Int x = radarX + BUTTON_GAP + i * (buttonWidth + BUTTON_GAP);
		const Int y = barY + BUTTON_GAP;
		s_buttonRegions[i].lo.x = x;
		s_buttonRegions[i].lo.y = y;
		s_buttonRegions[i].hi.x = x + buttonWidth;
		s_buttonRegions[i].hi.y = y + buttonHeight;
		drawButton(scheme, x, y, buttonWidth, buttonHeight, isButtonOn(i), waitLeft == 0 && isInside(s_buttonRegions[i], mouse));
		drawText(i, getButtonText(i), x + TEXT_MARGIN, y + 3, buttonWidth - 2 * TEXT_MARGIN, waitLeft > 0 ? BAR_COLOR_TEXT_WAIT : BAR_COLOR_TEXT);
	}

	// While the allies wait, a shade covers the buttons and shrinks to the right until they take orders again.
	if (waitLeft > 0)
	{
		const Int innerWidth = radarWidth - 2 * BUTTON_GAP;
		const Int shadeWidth = (Int)((Real)innerWidth * waitLeft / CoopAllyOrders::getCooldownFrames());
		TheDisplay->drawFillRect(radarX + BUTTON_GAP + innerWidth - shadeWidth, barY + BUTTON_GAP, shadeWidth, buttonHeight, BAR_COLOR_WAIT);
		TheDisplay->drawFillRect(radarX + BUTTON_GAP, barY + barHeight - BUTTON_GAP - 2, innerWidth - shadeWidth, 2,
			scheme ? scheme->m_borderActionColor : BAR_COLOR_BORDER);
	}

	if (s_pickOrder != CoopAllyOrders::ORDER_FREE || waitLeft > 0)
	{
		UnicodeString hint;
		if (waitLeft > 0)
			hint.format(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyWait", L"Allies take orders again in %d s"),
				(Int)((waitLeft + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND));
		else if (s_pickOrder == CoopAllyOrders::ORDER_ATTACK)
			hint = TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyPickAttack", L"Click the map or radar to attack. Right click: cancel");
		else
			hint = TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyPickGuard", L"Click the map or radar to guard. Right click: cancel");
		const Int hintY = barY - s_font->height - 4;
		drawPanel(scheme, radarX, hintY - 2, radarWidth, s_font->height + 4);
		drawText(BUTTON_COUNT, hint, radarX + TEXT_MARGIN, hintY, radarWidth - 2 * TEXT_MARGIN, BAR_COLOR_HINT);
		s_region.lo.y = hintY - 2;
	}
}

//-------------------------------------------------------------------------------------------------
static void onButton(Int button)
{
	Coord3D noPos;
	noPos.zero();
	switch (button)
	{
		case BUTTON_ATTACK:
			s_pickOrder = s_pickOrder == CoopAllyOrders::ORDER_ATTACK ? CoopAllyOrders::ORDER_FREE : CoopAllyOrders::ORDER_ATTACK;
			break;
		case BUTTON_GUARD:
			s_pickOrder = s_pickOrder == CoopAllyOrders::ORDER_GUARD ? CoopAllyOrders::ORDER_FREE : CoopAllyOrders::ORDER_GUARD;
			break;
		case BUTTON_DEFEND_BASE:
			s_pickOrder = CoopAllyOrders::ORDER_FREE;
			CoopAllyOrders::sendOrder(CoopAllyOrders::ORDER_DEFEND_BASE, noPos);
			break;
		case BUTTON_FREE:
			s_pickOrder = CoopAllyOrders::ORDER_FREE;
			CoopAllyOrders::sendOrder(CoopAllyOrders::ORDER_FREE, noPos);
			break;
	}
}

//-------------------------------------------------------------------------------------------------
static void sendPickedOrder(const Coord3D& pos)
{
	const CoopAllyOrders::OrderType order = s_pickOrder;
	s_pickOrder = CoopAllyOrders::ORDER_FREE;
	CoopAllyOrders::sendOrder(order, pos);
}

//-------------------------------------------------------------------------------------------------
/// Before the windows: the buttons, and the radar while an order waits for its point.
static Bool onLeftDownBeforeWindows(const ICoord2D& pixel)
{
	for (Int i = 0; i < BUTTON_COUNT; ++i)
	{
		if (isInside(s_buttonRegions[i], pixel))
		{
			if (CoopAllyOrders::getCooldownFramesLeft() == 0)
				onButton(i);
			return TRUE;
		}
	}
	if (isInside(s_region, pixel))
		return TRUE;

	Coord3D pos;
	if (s_pickOrder != CoopAllyOrders::ORDER_FREE && TheRadar && TheRadar->screenPixelToWorld(&pixel, &pos))
	{
		sendPickedOrder(pos);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// After the windows: a click that no window took is on the map.
static Bool onLeftDownAfterWindows(const ICoord2D& pixel)
{
	Coord3D pos;
	if (s_pickOrder == CoopAllyOrders::ORDER_FREE || !TheTacticalView || !TheTacticalView->screenToTerrain(&pixel, &pos))
		return FALSE;
	sendPickedOrder(pos);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool cancelPick()
{
	if (s_pickOrder == CoopAllyOrders::ORDER_FREE)
		return FALSE;
	s_pickOrder = CoopAllyOrders::ORDER_FREE;
	return TRUE;
}

}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition CoopAllyOrderBarTranslator::translateGameMessage(const GameMessage* msg)
{
	using namespace CoopAllyOrderBar;

	switch (msg->getType())
	{
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		{
			if (!canGiveOrders())
				return KEEP_MESSAGE;
			const ICoord2D pixel = msg->getArgument(0)->pixel;
			m_isLeftPressed = m_isAfterWindows ? onLeftDownAfterWindows(pixel) : onLeftDownBeforeWindows(pixel);
			return m_isLeftPressed ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK:
			// Before the windows, so that a right click anywhere cancels. The press goes on, so that the
			// right button still drags the camera; only a release without a drag cancels.
			m_isRightPressed = !m_isAfterWindows && s_pickOrder != CoopAllyOrders::ORDER_FREE;
			m_isRightDragged = FALSE;
			m_rightPressPixel = msg->getArgument(0)->pixel;
			return KEEP_MESSAGE;
		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
			return m_isLeftPressed ? DESTROY_MESSAGE : KEEP_MESSAGE;
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DRAG:
			if (m_isRightPressed)
			{
				const ICoord2D pixel = msg->getArgument(0)->pixel;
				if (abs(pixel.x - m_rightPressPixel.x) > DRAG_PIXELS || abs(pixel.y - m_rightPressPixel.y) > DRAG_PIXELS)
					m_isRightDragged = TRUE;
			}
			return KEEP_MESSAGE;
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			const Bool wasPressed = m_isLeftPressed;
			m_isLeftPressed = FALSE;
			return wasPressed ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
		{
			// A click, not a drag: cancel, and eat the release so that it gives no move order.
			const Bool isClick = m_isRightPressed && !m_isRightDragged;
			m_isRightPressed = FALSE;
			return isClick && cancelPick() ? DESTROY_MESSAGE : KEEP_MESSAGE;
		}
		case GameMessage::MSG_RAW_KEY_DOWN:
			if (!m_isAfterWindows && msg->getArgument(0)->integer == KEY_ESC && cancelPick())
				return DESTROY_MESSAGE;
			return KEEP_MESSAGE;
		default:
			return KEEP_MESSAGE;
	}
}

#endif // ENABLE_COOP_CAMPAIGN
