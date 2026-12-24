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

// CoopAllyOrderBar.h
// The buttons above the radar with which human players of a coop game give orders to the computer
// players with the skirmish AI (see CoopAllyOrders). Only shown if the game has such players.
//
// Attack and Guard wait for a click on the map or on the radar; a right click (not a drag of the camera)
// or Esc cancels. The buttons have the look of the control bar of the faction of the local player.
// Defend base and Free give their order at once.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Buttons for the orders to coop computer players.

#include "Common/MessageStream.h"

namespace CoopAllyOrderBar
{

/// Must be called once for every drawn frame.
void draw();

}

/// Input of the order buttons. One instance goes before the window translator, for the buttons and the
/// radar, and one after it, for clicks on the map that no window took.
class CoopAllyOrderBarTranslator : public GameMessageTranslator
{
public:
	explicit CoopAllyOrderBarTranslator(Bool isAfterWindows) : m_isAfterWindows(isAfterWindows), m_isLeftPressed(FALSE), m_isRightPressed(FALSE), m_isRightDragged(FALSE) {}
	virtual GameMessageDisposition translateGameMessage(const GameMessage* msg) override;

private:
	Bool m_isAfterWindows;
	Bool m_isLeftPressed;		///< the release belongs to this translator if the press did
	Bool m_isRightPressed;	///< a right click while an order waits for its point cancels it
	Bool m_isRightDragged;	///< the right button moved the camera, so it does not cancel
	ICoord2D m_rightPressPixel;
};

#endif // ENABLE_COOP_CAMPAIGN
