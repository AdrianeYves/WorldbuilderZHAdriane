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

// CoopBattlefield.h
// What the skirmish AI of a coop computer player (see CoopAllyAI) needs to know about the map, made
// while the game runs instead of being placed in WorldBuilder.
//
// Skirmish maps have trigger areas around each start position and a CombatZone, and Center, Flank
// and Backdoor waypoint paths into each base. Campaign maps have none of them. For each ally this
// makes:
//   - the trigger areas CoopAI<N>_MyInnerPerimeter, _MyOuterPerimeter, _EnemyInnerPerimeter,
//     _EnemyOuterPerimeter and _CombatZone, as circles around its base, around the nearest enemy
//     base and half way between them.
//   - the paths CoopAI<N>_Center, _Flank and _Backdoor from its base into the enemy base, found on
//     a grid of the map from the pathfinder. Each follows a curve like the paths of skirmish maps,
//     straight or bent to one side, picked where the map has ground for it. They go around
//     structures, cliffs and water, through the middle of gaps, prefer the waypoint paths of the
//     map, keep away from each other, and the straight line between two waypoints is always clear.
//     The waypoints are also on the paths Center<N>, Flank<N> and Backdoor<N>, which the skirmish AI
//     uses to place its base defenses.
// If the map has a waypoint path with the label Coop_Player_<N>_Center, _Flank or _Backdoor, the ally uses
// it instead of making that one. It never moves.
//
// The copy of the skirmish scripts of the ally uses these names. They are moved to the new enemy
// base when the ally attacks another one, at most once every 30 seconds.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 The battlefield of the skirmish AI of coop computer players.

#include "Common/AsciiString.h"

namespace CoopBattlefield
{

enum Area
{
	AREA_MY_INNER_PERIMETER,
	AREA_MY_OUTER_PERIMETER,
	AREA_ENEMY_INNER_PERIMETER,
	AREA_ENEMY_OUTER_PERIMETER,
	AREA_COMBAT_ZONE,
	AREA_COUNT
};

enum Route
{
	ROUTE_CENTER,
	ROUTE_FLANK,
	ROUTE_BACKDOOR,
	ROUTE_COUNT
};

/// Name of the trigger area of the ally of side CoopPlayer<sideIndex + 1>.
void makeAreaName(Int sideIndex, Area area, AsciiString& name);

/// Name of the path of the ally that its scripts use. Like the skirmish paths, the waypoints have this
/// name with the start position of the enemy appended.
void makeRouteName(Int sideIndex, Route route, AsciiString& name);

/// Forgets the areas and paths of the previous game. The map deletes them itself.
void reset();

/// Makes or moves the areas and paths of the allies. Must be called once every logic frame.
void update();

}

#endif // ENABLE_COOP_CAMPAIGN
