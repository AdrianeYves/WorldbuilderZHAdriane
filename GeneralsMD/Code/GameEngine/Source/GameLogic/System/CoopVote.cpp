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

// CoopVote.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameLogic/CoopVote.h"

#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameClient/CoopVoteDialog.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/CoopCampaign.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace CoopVote
{

struct Vote
{
	Int id;
	AsciiString flagName;
	Bool flagValue;
	AsciiString question;
	Int seconds;
	Options options;
	UnsignedInt endFrame;								///< only valid while the vote is running, 0 is no limit
	Bool hasVotedYes[MAX_PLAYER_COUNT];
	Bool isRejected;
};

// All of this only changes with scripts and network messages, so it is the same for all players.
static std::list<Vote> s_votes;		///< the first one is running, the others wait for it
static Bool s_isRunning = FALSE;
static Int s_lastVoteID = 0;
static std::vector<AsciiString> s_finishedFlags;

//-------------------------------------------------------------------------------------------------
void reset()
{
	s_votes.clear();
	s_isRunning = FALSE;
	s_lastVoteID = 0;
	s_finishedFlags.clear();
	CoopVoteDialog::close();
}

//-------------------------------------------------------------------------------------------------
static Bool isVoter(Player* player)
{
	if (!player || player->getPlayerType() != PLAYER_HUMAN || !player->isPlayerActive())
		return FALSE;
	if (!CoopCampaign::isActive())
		return TRUE;

	// Sides that nobody plays can still be human in the map. See CoopCampaign::markEmptySides.
	return KEYNAME(player->getPlayerNameKey()).startsWith("CoopPlayer") && player->getMpStartIndex() >= 0;
}

//-------------------------------------------------------------------------------------------------
static void countVotes(const Vote& vote, Int& numYes, Int& numVoters)
{
	numYes = 0;
	numVoters = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		if (!isVoter(ThePlayerList->getNthPlayer(i)))
			continue;
		++numVoters;
		if (vote.hasVotedYes[i])
			++numYes;
	}
}

//-------------------------------------------------------------------------------------------------
void start(const AsciiString& flagName, Bool flagValue, const AsciiString& question, Int seconds, const Options& options)
{
	for (std::list<Vote>::const_iterator it = s_votes.begin(); it != s_votes.end(); ++it)
	{
		if (it->flagName == flagName)
			return;
	}

	std::vector<AsciiString>::iterator finished = std::find(s_finishedFlags.begin(), s_finishedFlags.end(), flagName);
	if (finished != s_finishedFlags.end())
		s_finishedFlags.erase(finished);

	Vote vote;
	vote.id = ++s_lastVoteID;
	vote.flagName = flagName;
	vote.flagValue = flagValue;
	vote.question = question;
	vote.seconds = std::max(0, seconds);
	vote.options = options;
	vote.endFrame = 0;
	vote.isRejected = FALSE;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		vote.hasVotedYes[i] = FALSE;
	s_votes.push_back(vote);
}

//-------------------------------------------------------------------------------------------------
Bool isFinished(const AsciiString& flagName)
{
	return std::find(s_finishedFlags.begin(), s_finishedFlags.end(), flagName) != s_finishedFlags.end();
}

//-------------------------------------------------------------------------------------------------
Bool isPausingGame()
{
	return s_isRunning && s_votes.front().options.isPausingGame;
}

//-------------------------------------------------------------------------------------------------
static void setFlag(const AsciiString& flagName, Bool value)
{
	ScriptAction* action = newInstance(ScriptAction)(ScriptAction::SET_FLAG);
	action->getParameter(0)->friend_setString(flagName);
	action->getParameter(1)->friend_setInt(value ? 1 : 0);
	TheScriptEngine->friend_executeAction(action, nullptr);
	deleteInstance(action);
}

//-------------------------------------------------------------------------------------------------
static void finish(Bool isAccepted)
{
	const Vote vote = s_votes.front();
	s_votes.pop_front();
	s_isRunning = FALSE;
	s_finishedFlags.push_back(vote.flagName);

	if (isAccepted)
	{
		setFlag(vote.flagName, vote.flagValue);
		TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopVoteAccepted", L"The vote has passed"));
	}
	else if (vote.isRejected)
	{
		TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopVoteRejected", L"The vote has failed"));
	}
	else
	{
		TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopVoteTimeout", L"The vote has failed: time is up"));
	}
}

//-------------------------------------------------------------------------------------------------
static void updateDialog()
{
	const Bool isPlayback = TheRecorder && TheRecorder->isPlaybackMode();
	const Player* localPlayer = ThePlayerList->getLocalPlayer();
	const Int localIndex = localPlayer->getPlayerIndex();
	if (!s_isRunning || isPlayback || !isVoter(ThePlayerList->getNthPlayer(localIndex)))
	{
		CoopVoteDialog::close();
		return;
	}

	const Vote& vote = s_votes.front();
	Int numYes = 0;
	Int numVoters = 0;
	countVotes(vote, numYes, numVoters);

	Int secondsLeft = 0;
	if (vote.endFrame != 0)
		secondsLeft = (Int)(vote.endFrame - TheGameLogic->getFrame() + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND;
	CoopVoteDialog::show(vote.id, vote.question, numYes, numVoters, secondsLeft,
		vote.options.isBlockingInput, vote.options.isHidingBackground);
}

//-------------------------------------------------------------------------------------------------
void update()
{
	if (!s_isRunning && !s_votes.empty())
	{
		Vote& next = s_votes.front();
		next.endFrame = next.seconds > 0 ? TheGameLogic->getFrame() + next.seconds * LOGICFRAMES_PER_SECOND : 0;
		s_isRunning = TRUE;
	}

	if (s_isRunning)
	{
		// Counted every time, because players can leave during the vote.
		const Vote& vote = s_votes.front();
		Int numYes = 0;
		Int numVoters = 0;
		countVotes(vote, numYes, numVoters);

		if (vote.isRejected || numVoters == 0)
			finish(FALSE);
		else if (numYes == numVoters)
			finish(TRUE);
		else if (vote.endFrame != 0 && TheGameLogic->getFrame() >= vote.endFrame)
			finish(FALSE);
	}

	updateDialog();
}

//-------------------------------------------------------------------------------------------------
void sendVote(Int voteID, Bool isYes)
{
	GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_COOP_VOTE);
	msg->appendIntegerArgument(voteID);
	msg->appendIntegerArgument(isYes ? 1 : 0);
}

//-------------------------------------------------------------------------------------------------
static void announceVote(Player& player, const Vote& vote, Bool isYes)
{
	Int numYes = 0;
	Int numVoters = 0;
	countVotes(vote, numYes, numVoters);

	UnicodeString text = player.getPlayerDisplayName();
	if (isYes)
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:CoopVoteYes", L" votes YES (%d/%d)", numYes, numVoters));
	else
		text.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopVoteNo", L" votes NO"));
	TheInGameUI->messageNoFormat(text);
}

//-------------------------------------------------------------------------------------------------
void onVoteMessage(Player* player, const GameMessage* msg)
{
	// The vote can be over by the time that the message arrives.
	if (!s_isRunning || msg->getArgumentCount() < 2 || msg->getArgument(0)->integer != s_votes.front().id)
		return;
	if (!isVoter(player) || player->getPlayerIndex() < 0 || player->getPlayerIndex() >= MAX_PLAYER_COUNT)
		return;

	Vote& vote = s_votes.front();
	const Bool isYes = msg->getArgument(1)->integer != 0;
	if (isYes)
		vote.hasVotedYes[player->getPlayerIndex()] = TRUE;
	else
		vote.isRejected = TRUE;
	announceVote(*player, vote, isYes);
}

}

#endif // ENABLE_COOP_CAMPAIGN
