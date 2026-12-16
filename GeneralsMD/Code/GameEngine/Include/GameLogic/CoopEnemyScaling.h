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

// CoopEnemyScaling.h
// Makes the enemies of a coop map stronger the more players there are, without changes to the map. It
// is off unless the campaigncoop.ini of the map turns it on.
//
// Only what the map defines is scaled: the unit counts of teams, the starting cash and the build times
// of sides, and the max health of their buildings. The AI itself is untouched. Units that are placed on the map or that scripts create one by
// one are not part of a team definition and keep their number.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

class GameInfo;
class Object;
class Player;

namespace CoopEnemyScaling
{

/// Scales the enemies of the loaded coop map. Must be called before the players are created.
void applyToMap(const GameInfo& gameInfo);

/// Returns the cash that a player gets if a script sets their cash to the given amount.
Int scaleScriptCash(const Player& player, Int cash);

/// Number of players after the first in the running coop game, which the enemy percents are multiplied with.
Int getNumExtraPlayers();

/// Returns the max health that the object gets instead of the given one. Only enemy buildings change.
Real getBuildingMaxHealth(const Object* obj, Real maxHealth);

/// Gives a new enemy building more max health, and keeps its share of health the same.
void scaleBuildingHealth(Object* obj);

}

#endif // ENABLE_COOP_CAMPAIGN
