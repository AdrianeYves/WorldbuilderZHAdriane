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

// CoopCampaign.h
// Lets human lobby players take over pre-defined sides of a map, so a map authored with its own
// sides, teams and scripts (such as a campaign mission) can be played in a multiplayer lobby game.
//
// A map opts in by naming its human-controllable sides "CoopPlayer1", "CoopPlayer2", ... in
// WorldBuilder. Maps without a side named "CoopPlayer1" are never affected.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

class GameInfo;
class Object;
class Player;

namespace CoopCampaign
{

/// True if the currently loaded map defines a side named "CoopPlayer1".
Bool isActive();

/// Hands the map side CoopPlayerN to the given lobby slot: human controlled for a human slot,
/// computer controlled for an AI slot. Returns FALSE (and changes nothing) if the slot gets no coop
/// side, in which case the caller must create the regular player<N> side for it.
Bool assignSlotToSide(const GameInfo& gameInfo, Int slotIndex);

/// Name of the map side controlled by the given lobby slot. Returns FALSE if the map is not a
/// coop map or the slot does not control a side (observers, or more players than coop sides).
Bool getSideNameForSlot(const GameInfo& gameInfo, Int slotIndex, AsciiString& sideName);

/// Names of the waypoints where the given lobby slot gets the command center and the starting units of
/// its faction, like Player_N_Start and Player_N_Rally in skirmish: Coop_Player_N and Coop_Player_N_Rally.
/// Returns FALSE (and changes nothing) if the slot does not control a coop side or the loaded map does
/// not have Coop_Player_N, in which case the map already contains the units of the player.
Bool getStartWaypointNames(const GameInfo& gameInfo, Int slotIndex, AsciiString& startName, AsciiString& rallyName);

/// Gives the CoopPlayerN sides that no slot controls the start position "none", so map scripts can
/// detect them with the condition "starting position is 0" and hand their units to another player.
void markEmptySides(const GameInfo& gameInfo);

/// Applies the coop options of the game to the loaded map. Must be called before the players are created.
void applyOptions(GameInfo& gameInfo);

/// Puts the money of all human coop players into one pool, if the options of the game say so. Must be
/// called after the players are created.
void shareMoney(const GameInfo& gameInfo);

/// Remembers the human coop players that share the bonuses of tech buildings, if the options of the
/// game say so. Must be called for every game after the players are created, also without a GameInfo.
void shareTechBonuses(const GameInfo* gameInfo);

/// The players that get the bonus of a tech building: its owner, plus the other human coop players if
/// the owner is one of them and tech bonuses are shared. Other objects only give it to the owner. The
/// array must hold MAX_PLAYER_COUNT players. Returns how many were put into it.
Int getTechBonusPlayers(const Object* building, Player* owner, Player** players);

/// FALSE if the objects that the map places for this player must not be created, because it is a
/// CoopPlayerN side that nobody plays and the options of the game say that it gets nothing then.
Bool shouldCreateMapObjects(Player* owner);

/// Must be called when a player quits, surrenders or loses the connection. Their units, buildings and
/// money always go to CoopPlayer1, who is the host. If the host leaves, everybody loses the mission,
/// unless the options of the game say that the others continue. The next player then gets everything.
/// Returns FALSE (and does nothing) if the player has no coop side, so the regular rules apply.
Bool onPlayerLeft(Player& player);

}

#endif // ENABLE_COOP_CAMPAIGN
