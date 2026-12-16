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

// CoopMapCategory.h
// Adds the category "Unofficial: Coop" next to the official and unofficial maps of the LAN map selection.
// The button is created in code with the look of the existing ones, so no window file has to be changed.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

class GameWindow;

namespace CoopMapCategory
{

/// Creates the button in the row of the two given buttons, which become narrower to make room for it.
void createButton(GameWindow* officialButton, GameWindow* unofficialButton);

/// Shows the category as the selected one. Does not fill the map list.
void selectButton(GameWindow* parent);

Bool isButton(GameWindow* control);

/// Fills the list with the coop maps of the user.
void populate(GameWindow* mapList, const AsciiString& mapToSelect);

}

#endif // ENABLE_COOP_CAMPAIGN
