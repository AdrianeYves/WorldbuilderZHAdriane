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

// CoopDebug.h
// Cheats and team information to test the maps of coop campaigns. It works in release builds and is
// switched on with "DebugMode = Yes" in the campaigncoop.ini. The GUI for it is the CoopDebugPanel.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"
#include "Common/GameCommon.h"
#include "GameClient/Color.h"

class GameMessage;
class Player;

namespace CoopDebug
{

enum Cheat CPP_11(: Int)
{
	CHEAT_REVEAL_MAP,				///< on or off, for the player that uses it
	CHEAT_INSTANT_BUILD,		///< on or off, for the player that uses it
	CHEAT_INVINCIBLE,				///< on or off, for the player that uses it
	CHEAT_ADD_MONEY,
	CHEAT_ADD_RANK,
	CHEAT_ADD_GENERALS_POINTS,
	CHEAT_KILL_OBJECT,			///< needs the id of the object
	CHEAT_KILL_ENEMY_UNITS,
	CHEAT_WIN,
	CHEAT_LOSE,

	CHEAT_COUNT
};

/// What an enemy team does. Sorted by how interesting it is.
enum TeamState CPP_11(: Int)
{
	TEAM_STATE_BUILDING,		///< units are in production
	TEAM_STATE_QUEUED,			///< selected by the AI, but no factory works on it
	TEAM_STATE_GATHERING,		///< all units are built, the team waits to get its orders
	TEAM_STATE_ALIVE,
	TEAM_STATE_DESTROYED,
	TEAM_STATE_CANCELLED,		///< the AI gave up on building it
	TEAM_STATE_MERGED,			///< the units live on in other teams
	TEAM_STATE_WAITING,			///< the AI can build it, but does not at the moment
	TEAM_STATE_SCRIPT_ONLY,	///< the AI never builds it on its own, only a script can

	TEAM_STATE_COUNT
};

struct TeamReport
{
	AsciiString sideName;
	AsciiString teamName;
	Color sideColor;
	TeamState state;
	AsciiString stateText;	///< the state with details, for example "BUILDING 2/5"
	Int numUnits;						///< living units in all teams of this type
	Int numSpawned;					///< how many teams of this type were completed so far
	Int numLost;						///< how many of them were destroyed so far
};

/// TRUE while a coop map is played with the debug mode switched on.
Bool isEnabled();

/// Forgets everything about the previous game. Must be called when a game starts.
void reset();

/// Must be called once in every logic frame.
void update();

/// Asks for a cheat for the local player. It travels through the command list like any other order, so
/// all players of a network game execute it in the same frame and replays contain it.
void sendCheat(Cheat cheat, ObjectID objectID = INVALID_ID);

/// Executes a cheat that was asked for with sendCheat.
void onCheatMessage(Player* player, const GameMessage* msg);

/// TRUE if the cheat can be switched on and is on for this player.
Bool isCheatOn(const Player* player, Cheat cheat);

/// Lists the teams of all enemies of the coop players. Does not change anything in the game.
void getTeamReports(std::vector<TeamReport>& reports);

}

#endif // ENABLE_COOP_CAMPAIGN
