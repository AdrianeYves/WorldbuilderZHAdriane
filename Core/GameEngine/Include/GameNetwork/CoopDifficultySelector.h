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

// CoopDifficultySelector.h
// Lets the host of a coop map select the difficulty of the mission. The control is created next to the
// title of the lobby, with the look of the starting cash control, so no window file has to be changed.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

class GameInfo;
class GameWindow;
class UserPreferences;

namespace CoopDifficultySelector
{

/// Shows the difficulty of the game. The control only exists for coop maps, and only the host can use it.
void update(GameInfo* game, GameWindow* comboStartingCash);

/// Takes over the new selection if the control is the difficulty selector. Returns TRUE if the
/// difficulty has changed.
Bool handleSelection(GameWindow* control, GameInfo* game);

/// Remembers the difficulty for the next game.
void save(const GameInfo& game, UserPreferences& preferences);
void restore(GameInfo& game, const UserPreferences& preferences);

}

#endif // ENABLE_COOP_CAMPAIGN
