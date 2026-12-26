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

// CoopAllyAI.h
// The skirmish AI for computer players of coop maps.
//
// A CoopPlayerN side that a computer slot plays gets the regular skirmish AI if the map has the
// waypoint Coop_Player_AI_N. The setting AllowCoopPlayerNAI = No keeps computer players out of the
// slot in the lobby, see CoopLobby. The player gets the
// command center and the starting units of its faction at that waypoint, and the scripts and teams of
// its faction from Data\Scripts\SkirmishScripts.scb. Those are copied for the player, so the file and
// the skirmish games stay unchanged. The scripts, teams and name of the side in the map are kept.
//
// Without the waypoint the side keeps the AI of the map, as before.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 The skirmish AI for computer players of coop maps.

#include "Common/AsciiString.h"

class Dict;
class GameInfo;
class Player;
class Team;

namespace CoopAllyAI
{

/// Finds the CoopPlayerN sides that get the skirmish AI and reads the skirmish scripts for them. Must be
/// called after the lobby slots got their sides and before the players are created.
void prepare(const GameInfo& gameInfo);

/// TRUE if the map side of that name gets the skirmish AI in the current game.
Bool isAllySide(const AsciiString& sideName);

/// Names of the waypoints where the given side (counted from 0) gets the command center and the starting
/// units: Coop_Player_AI_N and Coop_Player_AI_N_Rally. Returns FALSE if the side gets no skirmish AI.
Bool getStartWaypointNames(Int sideIndex, AsciiString& startName, AsciiString& rallyName);

/// Gives the player the scripts and teams of the skirmish AI of its faction, on top of those that the map
/// has for it. Must be called while the player is created, for a side that isAllySide().
void attachToPlayer(Player& player, const Dict& sideDict);

/// TRUE if the team is one that the skirmish AI of an ally builds for its army, so it follows the orders
/// of the human players (see CoopAllyOrders). Base defense, garrison, dozer, base expansion and capture
/// teams, and the teams of the map, are not.
Bool isOrderableTeam(const Team& team);

}

#endif // ENABLE_COOP_CAMPAIGN
