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

// CoopLobby.h
// Lobby rules for coop maps (maps with sides named "CoopPlayer1", "CoopPlayer2", ...). The map decides
// how many player slots there are and which faction and color each of them has. Everything the map does
// not allow is closed and cannot be selected. Nothing in here affects any other map.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

class GameInfo;
class GameSlot;
class GameWindow;
class UnicodeString;

namespace CoopLobby
{

/// 0-based index of the CoopPlayerN side that belongs to a lobby slot, or -1 if it has none. Slot N owns
/// side N. A player sitting in a slot that the map does not have gets the first side without a player.
Int getSideIndexForSlot(const GameInfo& game, Int slotIndex, Int numSides);

/// TRUE if the player who controls the side can choose a faction, because the map has the waypoint
/// Coop_Player_N where the player gets the starting base of that faction. Computer players never can.
Bool isFactionChoiceAllowed(const GameInfo& game, const GameSlot& slot, Int sideIndex);

/// TRUE if the host can select a computer player for the slot. The setting AllowCoopPlayerNAI forbids it.
Bool isAIAllowed(const GameInfo& game, Int slotIndex);

/// Host only: closes the slots that the map does not have, removes computer players that are not allowed, gives every player the faction and color of
/// the side they will control, unless they can choose the faction, and applies the settings of the coop campaign that the map belongs to.
void enforceSlots(GameInfo* game);

/// Coop maps are never sent to other players, because their campaign files would be missing. Everybody has
/// to install them before. Also works for players who do not have the map, if the host sent coop options.
Bool isMapTransferAllowed(const GameInfo& game);

/// Returns TRUE and the text to show if the game can not start, because it is a coop map and a player does
/// not have the same map as the host.
Bool isPlayerMissingMap(const GameInfo& game, UnicodeString& text);

/// Disables the color, faction, team and start position controls, because the map defines all of them.
/// The faction stays available for players who can choose it.
void lockSlotControls(GameInfo* game, GameWindow* comboColor[], GameWindow* comboPlayerTemplate[],
	GameWindow* comboTeam[], GameWindow* buttonMapStartPosition[]);

/// Shows the faction and a box with the exact color that each slot will play with and grays out the slots that the map does not have.
/// Also removes the computer players from the player lists of the slots that do not allow them.
void updateSlotDisplay(GameInfo* game, GameWindow* comboPlayer[], GameWindow* comboColor[],
	GameWindow* comboPlayerTemplate[], GameWindow* comboTeam[]);

/// Returns the label of the starting cash, or nullptr if the window file has none.
GameWindow* findCashLabel(GameWindow* comboStartingCash);

/// Hides the starting cash and its label while the coop campaign does not offer it.
void updateCashDisplay(const GameInfo* game, GameWindow* comboStartingCash);

}

#endif // ENABLE_COOP_CAMPAIGN
