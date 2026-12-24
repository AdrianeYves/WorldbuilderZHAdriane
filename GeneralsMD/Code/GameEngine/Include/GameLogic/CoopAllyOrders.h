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

// CoopAllyOrders.h
// Orders that the human players of a coop game give to the computer players with the skirmish AI
// (see CoopAllyAI), like the co-commander of RA3.
//
// Any human player can give an order. It goes to all those computer players, and the last one counts.
// While an order is active, the teams of their army go to the point of the order whenever their skirmish
// scripts would send them hunting, to a guard area or along an attack path. Production and attack waves
// go on as before. Base defense, garrison, dozer, base expansion and capture teams never obey.
//
//   Attack here:   attack-move to the point, then guard it. Once no enemy has been near it for a while,
//                  the allies guard it some more and then go back to their own plan.
//   Guard here:    guard the point until another order.
//   Defend my base: guard the base of the player who gave the order until another order.
//   Free:          back to their own plan.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Orders for the skirmish AI of coop computer players.

#include "Lib/BaseType.h"

class GameMessage;
class Player;
class Team;

namespace CoopAllyOrders
{

enum OrderType
{
	ORDER_FREE,
	ORDER_ATTACK,
	ORDER_GUARD,
	ORDER_DEFEND_BASE,
	ORDER_COUNT
};

/// TRUE if the current game has computer players that take orders.
Bool hasAllies();

/// Sends the order of the local player to everybody. The position is not used for Free and Defend my base.
void sendOrder(OrderType order, const Coord3D& pos);

/// Network message MSG_COOP_ALLY_ORDER.
void onOrderMessage(Player* msgPlayer, const GameMessage* msg);

/// Called by the script actions that move a team. If an order is active and the team obeys orders, sends
/// the team to the point of the order and returns TRUE; the action must then do nothing else.
Bool redirectTeam(Team& team);

/// Forgets the order of the previous game.
void reset();

/// Ends Attack orders once their area is clear. Must be called once every logic frame.
void update();

}

#endif // ENABLE_COOP_CAMPAIGN
