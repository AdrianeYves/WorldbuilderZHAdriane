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

// CoopAllyBuild.h
// Where the coop computer players with the skirmish AI (see CoopAllyAI) put their buildings.
//
// The build list of the skirmish AI is made for the open start positions of skirmish maps. Campaign
// maps often have little room there, so for the allies its positions only give the direction: the
// building goes there if it can, else on the nearest free spot around it, turned if that helps. The
// spot that worked is kept for rebuilds. A building with no room anywhere near waits a few seconds
// before it is tried again, and the buildings after it in the list are built meanwhile.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Building placement of coop computer players.

#include "Lib/BaseType.h"

class BuildListInfo;
class Object;
class Player;
class ThingTemplate;

namespace CoopAllyBuild
{

/// TRUE if the player is a coop computer player with the skirmish AI.
Bool isAllyPlayer(const Player& player);

/// Finds where the dozer can put the building, starting at pos and angle, and changes them to it.
/// Returns FALSE if there is no room anywhere near; the build list entry then waits a while.
Bool findBuildPosition(const ThingTemplate& building, BuildListInfo& info, Object& dozer, Player& player, Coord3D& pos,
	Real& angle);

/// TRUE if the build list entry found no room a short while ago, so that the next ones are built first.
Bool isWaiting(const BuildListInfo& info);

/// Forgets the entries of the previous game.
void reset();

}

#endif // ENABLE_COOP_CAMPAIGN
