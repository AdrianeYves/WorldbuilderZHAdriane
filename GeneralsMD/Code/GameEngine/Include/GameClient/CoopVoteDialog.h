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

// CoopVoteDialog.h
// Message box with the buttons Yes and No for the votes of CoopVote. The game continues behind it,
// unless the vote pauses it.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"

namespace CoopVoteDialog
{

/// Opens the dialog or updates the open one. It closes after the player has answered this vote. If it
/// blocks the input or hides the background, it stays without buttons until everybody has answered.
/// The question is either a label of the string files or the text itself.
void show(Int voteID, const AsciiString& question, Int numYes, Int numVoters, Int secondsLeft,
	Bool isBlockingInput, Bool isHidingBackground);

void close();

}

#endif // ENABLE_COOP_CAMPAIGN
