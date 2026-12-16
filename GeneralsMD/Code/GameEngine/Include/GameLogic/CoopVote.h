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

// CoopVote.h
// Lets map scripts ask all human players a question. If everybody agrees, a script flag is set.
//
//   Action COOP_CALL_VOTE:          flag, value, question, time limit in seconds (0 is no limit),
//                                   pause the game, block other input, hide the background
//   Condition COOP_VOTE_FINISHED:   true after the vote on the flag has ended, whatever the result
//
// The flag keeps its value if a player votes no or if the time runs out.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

class GameMessage;
class Player;

namespace CoopVote
{

struct Options
{
	Bool isPausingGame;				///< units and scripts wait until the vote has ended
	Bool isBlockingInput;			///< only the dialog can be used
	Bool isHidingBackground;	///< the screen behind the dialog is black, also blocks the input
};

/// Forgets all votes. Must be called when the script engine is reset.
void reset();

/// Must be called once in every script engine update.
void update();

/// Calls a vote. If another one is running, it begins after that. Does nothing if there already is a
/// vote on the same flag.
void start(const AsciiString& flagName, Bool flagValue, const AsciiString& question, Int seconds, const Options& options);

/// TRUE if there was a vote on the flag and it has ended.
Bool isFinished(const AsciiString& flagName);

/// TRUE while a vote runs that pauses the game. The logic frames must go on, because the votes are
/// network messages that arrive with them.
Bool isPausingGame();

/// Sends the vote of the local player to all players.
void sendVote(Int voteID, Bool isYes);

/// Counts a vote that was sent with sendVote.
void onVoteMessage(Player* player, const GameMessage* msg);

}

#endif // ENABLE_COOP_CAMPAIGN
