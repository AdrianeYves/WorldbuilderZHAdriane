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

// CoopDebug.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameLogic/CoopDebug.h"

#include "Common/Dict.h"
#include "Common/Handicap.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/BuildAssistant.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/CoopCampaign.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/GameInfo.h"

namespace CoopDebug
{

static const Int MONEY_PER_CHEAT = 10000;
static const Int GENERALS_POINTS_PER_CHEAT = 5;
static const Real INSTANT_BUILD_TIME_FACTOR = 0.02f;
static const UnsignedInt UPDATE_INTERVAL = 5; // in logic frames

// ------------------------------------------------------------------------------------------------
// State of the running game. Nothing in here is used by the game itself.
// ------------------------------------------------------------------------------------------------

struct PlayerCheats
{
	PlayerCheats() : isMapRevealed(FALSE), isInstantBuild(FALSE), isInvincible(FALSE) {}

	Bool isMapRevealed;
	Bool isInstantBuild;
	Bool isInvincible;
	Handicap previousHandicap;							///< only valid with isInstantBuild
	std::vector<ObjectID> invincibleObjects;	///< only the ones that were not indestructible before
};

struct TrackedTeam
{
	TrackedTeam() : prototypeID(TEAM_PROTOTYPE_ID_INVALID), isSpawned(FALSE), wasQueued(FALSE), isSeen(FALSE) {}

	TeamPrototypeID prototypeID;
	std::vector<ObjectID> livingUnits;
	Bool isSpawned;		///< completed, and at least one unit was alive at the last check
	Bool wasQueued;
	Bool isSeen;
};

struct TeamHistory
{
	TeamHistory() : numSpawned(0), numLost(0), lastEnd(TEAM_STATE_COUNT) {}

	Int numSpawned;
	Int numLost;
	TeamState lastEnd;	///< how the last team ended, TEAM_STATE_COUNT if none did
};

typedef std::map<TeamID, TrackedTeam> TrackedTeamMap;
typedef std::map<TeamPrototypeID, TeamHistory> TeamHistoryMap;

static PlayerCheats s_playerCheats[MAX_PLAYER_COUNT];
static TrackedTeamMap s_trackedTeams;
static TeamHistoryMap s_teamHistories;

//-------------------------------------------------------------------------------------------------
Bool isEnabled()
{
	return TheGameInfo && TheGameInfo->getCoopOptions().isDebugMode
		&& TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
		&& CoopCampaign::isActive();
}

//-------------------------------------------------------------------------------------------------
void reset()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		s_playerCheats[i] = PlayerCheats();
	s_trackedTeams.clear();
	s_teamHistories.clear();
}

//-------------------------------------------------------------------------------------------------
static Player* getCoopPlayer(Int coopIndex)
{
	AsciiString sideName;
	CoopMapInfo::makeSideName(coopIndex, sideName);
	return ThePlayerList->findPlayerWithNameKey(NAMEKEY(sideName));
}

//-------------------------------------------------------------------------------------------------
static Bool isEnemyPlayer(const Player* player)
{
	if (!player || player->getPlayerType() != PLAYER_COMPUTER || !player->getDefaultTeam())
		return FALSE;
	if (player->getPlayerTemplate() && KEYNAME(player->getPlayerTemplate()->getNameKey()).startsWithNoCase("FactionCivilian"))
		return FALSE;

	Bool isEnemy = FALSE;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		const Player* coopPlayer = getCoopPlayer(coopIndex);
		if (!coopPlayer)
			break;
		if (coopPlayer == player)
			return FALSE;
		isEnemy = isEnemy
			|| coopPlayer->getRelationship(player->getDefaultTeam()) == ENEMIES
			|| player->getRelationship(coopPlayer->getDefaultTeam()) == ENEMIES;
	}
	return isEnemy;
}

// ------------------------------------------------------------------------------------------------
// Cheats
// ------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
static PlayerCheats* getPlayerCheats(const Player* player)
{
	const Int index = player ? player->getPlayerIndex() : -1;
	return index >= 0 && index < MAX_PLAYER_COUNT ? &s_playerCheats[index] : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool isCheatOn(const Player* player, Cheat cheat)
{
	const PlayerCheats* cheats = getPlayerCheats(player);
	if (!cheats)
		return FALSE;

	switch (cheat)
	{
		case CHEAT_REVEAL_MAP: return cheats->isMapRevealed;
		case CHEAT_INSTANT_BUILD: return cheats->isInstantBuild;
		case CHEAT_INVINCIBLE: return cheats->isInvincible;
		default: return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void sendCheat(Cheat cheat, ObjectID objectID)
{
	if (!isEnabled() || (TheRecorder && TheRecorder->isPlaybackMode()))
		return;

	GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_COOP_DEBUG_CHEAT);
	msg->appendIntegerArgument(cheat);
	msg->appendObjectIDArgument(objectID);
}

//-------------------------------------------------------------------------------------------------
static void toggleRevealMap(Player& player, PlayerCheats& cheats)
{
	cheats.isMapRevealed = !cheats.isMapRevealed;
	if (cheats.isMapRevealed)
	{
		ThePartitionManager->revealMapForPlayerPermanently(player.getPlayerIndex());
	}
	else
	{
		ThePartitionManager->undoRevealMapForPlayerPermanently(player.getPlayerIndex());
		ThePartitionManager->shroudMapForPlayer(player.getPlayerIndex());
	}
}

//-------------------------------------------------------------------------------------------------
static void toggleInstantBuild(Player& player, PlayerCheats& cheats)
{
	cheats.isInstantBuild = !cheats.isInstantBuild;
	if (cheats.isInstantBuild)
	{
		cheats.previousHandicap = *player.getHandicap();

		Dict handicap;
		handicap.setReal(NAMEKEY("HANDICAP_BUILDTIME_GENERIC"), INSTANT_BUILD_TIME_FACTOR);
		handicap.setReal(NAMEKEY("HANDICAP_BUILDTIME_BUILDINGS"), INSTANT_BUILD_TIME_FACTOR);
		player.getHandicap()->readFromDict(&handicap);
	}
	else
	{
		*player.getHandicap() = cheats.previousHandicap;
	}
}

//-------------------------------------------------------------------------------------------------
static void makeInvincible(Object* obj, void* userData)
{
	BodyModuleInterface* body = obj->getBodyModule();
	if (!body || body->isIndestructible() || obj->isEffectivelyDead())
		return;

	body->setIndestructible(TRUE);
	static_cast<PlayerCheats*>(userData)->invincibleObjects.push_back(obj->getID());
}

//-------------------------------------------------------------------------------------------------
static void toggleInvincible(Player& player, PlayerCheats& cheats)
{
	cheats.isInvincible = !cheats.isInvincible;
	if (cheats.isInvincible)
	{
		player.iterateObjects(makeInvincible, &cheats);
		return;
	}

	for (size_t i = 0; i < cheats.invincibleObjects.size(); ++i)
	{
		Object* obj = TheGameLogic->findObjectByID(cheats.invincibleObjects[i]);
		if (obj && obj->getBodyModule())
			obj->getBodyModule()->setIndestructible(FALSE);
	}
	cheats.invincibleObjects.clear();
}

//-------------------------------------------------------------------------------------------------
static void collectLivingUnit(Object* obj, void* userData)
{
	if (!obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_STRUCTURE))
		static_cast<std::vector<ObjectID>*>(userData)->push_back(obj->getID());
}

//-------------------------------------------------------------------------------------------------
static void killEnemyUnits()
{
	// Deaths can create and remove objects, so all of them are collected first.
	std::vector<ObjectID> units;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player* player = ThePlayerList->getNthPlayer(i);
		if (isEnemyPlayer(player))
			player->iterateObjects(collectLivingUnit, &units);
	}

	for (size_t unitIndex = 0; unitIndex < units.size(); ++unitIndex)
	{
		Object* obj = TheGameLogic->findObjectByID(units[unitIndex]);
		if (obj && !obj->isEffectivelyDead())
			obj->kill();
	}
}

//-------------------------------------------------------------------------------------------------
static void executeScriptAction(ScriptAction::ScriptActionType type)
{
	ScriptAction* action = newInstance(ScriptAction)(type);
	TheScriptActions->executeAction(action);
	deleteInstance(action);
}

//-------------------------------------------------------------------------------------------------
// Everybody gets to see who used a cheat.
static void announceCheat(Player& player, Cheat cheat)
{
	const char* const names[] =
	{
		"reveal map", "instant build", "invincible", "more money", "higher rank", "more general's points",
		"kill selected", "kill all enemy units", "win mission", "lose mission",
	};
	static_assert(ARRAY_SIZE(names) == CHEAT_COUNT, "Incorrect array size");

	AsciiString text;
	text.format(" - DEBUG: %s", names[cheat]);
	if (cheat == CHEAT_REVEAL_MAP || cheat == CHEAT_INSTANT_BUILD || cheat == CHEAT_INVINCIBLE)
		text.concat(isCheatOn(&player, cheat) ? " ON" : " OFF");

	UnicodeString suffix;
	suffix.translate(text);
	UnicodeString message = player.getPlayerDisplayName();
	message.concat(suffix);
	TheInGameUI->messageNoFormat(message);
}

//-------------------------------------------------------------------------------------------------
void onCheatMessage(Player* player, const GameMessage* msg)
{
	// The debug mode is the same for all players, so all of them ignore or execute the message.
	PlayerCheats* cheats = getPlayerCheats(player);
	if (!isEnabled() || !cheats || msg->getArgumentCount() < 2)
		return;

	const Int cheat = msg->getArgument(0)->integer;
	if (cheat < 0 || cheat >= CHEAT_COUNT)
		return;

	switch (cheat)
	{
		case CHEAT_REVEAL_MAP:
			toggleRevealMap(*player, *cheats);
			break;
		case CHEAT_INSTANT_BUILD:
			toggleInstantBuild(*player, *cheats);
			break;
		case CHEAT_INVINCIBLE:
			toggleInvincible(*player, *cheats);
			break;
		case CHEAT_ADD_MONEY:
			player->getMoney()->deposit(MONEY_PER_CHEAT, TRUE, FALSE);
			break;
		case CHEAT_ADD_RANK:
			player->setRankLevel(player->getRankLevel() + 1);
			break;
		case CHEAT_ADD_GENERALS_POINTS:
			player->addSciencePurchasePoints(GENERALS_POINTS_PER_CHEAT);
			break;
		case CHEAT_KILL_OBJECT:
		{
			Object* obj = TheGameLogic->findObjectByID(msg->getArgument(1)->objectID);
			if (!obj || obj->isEffectivelyDead())
				return;
			obj->kill();
			break;
		}
		case CHEAT_KILL_ENEMY_UNITS:
			killEnemyUnits();
			break;
		case CHEAT_WIN:
			executeScriptAction(ScriptAction::VICTORY);
			break;
		case CHEAT_LOSE:
			executeScriptAction(ScriptAction::DEFEAT);
			break;
	}

	announceCheat(*player, (Cheat)cheat);
}

// ------------------------------------------------------------------------------------------------
// Teams
// ------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
static const TeamInQueue* findInBuildQueue(const Player& player, const TeamPrototype* prototype)
{
	const AIPlayer* ai = player.getAIPlayer();
	if (!ai)
		return nullptr;

	for (DLINK_ITERATOR<TeamInQueue> iter = ai->iterate_TeamBuildQueue(); !iter.done(); iter.advance())
	{
		Team* team = iter.cur()->m_team;
		if (team && team->getPrototype() == prototype)
			return iter.cur();
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
static const TeamInQueue* findInReadyQueue(const Player& player, const TeamPrototype* prototype)
{
	const AIPlayer* ai = player.getAIPlayer();
	if (!ai)
		return nullptr;

	for (DLINK_ITERATOR<TeamInQueue> iter = ai->iterate_TeamReadyQueue(); !iter.done(); iter.advance())
	{
		Team* team = iter.cur()->m_team;
		if (team && team->getPrototype() == prototype && !iter.cur()->m_reinforcement)
			return iter.cur();
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
// TRUE while the AI still assembles this team. Reinforcements go to teams that are complete already.
static Bool isInQueue(const Player& player, const Team* team)
{
	const AIPlayer* ai = player.getAIPlayer();
	if (!ai)
		return FALSE;

	DLINK_ITERATOR<TeamInQueue> iter = ai->iterate_TeamBuildQueue();
	for (; !iter.done(); iter.advance())
	{
		if (iter.cur()->m_team == team && !iter.cur()->m_reinforcement)
			return TRUE;
	}
	for (iter = ai->iterate_TeamReadyQueue(); !iter.done(); iter.advance())
	{
		if (iter.cur()->m_team == team && !iter.cur()->m_reinforcement)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static void collectLivingMembers(const Team& team, std::vector<ObjectID>& members)
{
	for (DLINK_ITERATOR<Object> iter = team.iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		if (!iter.cur()->isEffectivelyDead())
			members.push_back(iter.cur()->getID());
	}
}

//-------------------------------------------------------------------------------------------------
static void endTeam(const TrackedTeam& tracked)
{
	TeamHistory& history = s_teamHistories[tracked.prototypeID];
	history.lastEnd = TEAM_STATE_DESTROYED;

	for (size_t i = 0; i < tracked.livingUnits.size(); ++i)
	{
		const Object* obj = TheGameLogic->findObjectByID(tracked.livingUnits[i]);
		if (obj && !obj->isEffectivelyDead())
		{
			history.lastEnd = TEAM_STATE_MERGED;
			return;
		}
	}
	++history.numLost;
}

//-------------------------------------------------------------------------------------------------
static void updateTeam(const Player& player, const TeamPrototype& prototype, const Team& team)
{
	TrackedTeam& tracked = s_trackedTeams[team.getID()];
	tracked.prototypeID = prototype.getID();
	tracked.isSeen = TRUE;

	std::vector<ObjectID> livingUnits;
	collectLivingMembers(team, livingUnits);

	const Bool wasQueued = tracked.wasQueued;
	tracked.wasQueued = isInQueue(player, &team);
	if (!tracked.wasQueued)
	{
		if (!tracked.isSpawned && !livingUnits.empty())
		{
			tracked.isSpawned = TRUE;
			++s_teamHistories[tracked.prototypeID].numSpawned;
		}
		else if (tracked.isSpawned && livingUnits.empty())
		{
			endTeam(tracked);
			tracked.isSpawned = FALSE;
		}
		else if (wasQueued && livingUnits.empty())
		{
			s_teamHistories[tracked.prototypeID].lastEnd = TEAM_STATE_CANCELLED;
		}
	}
	tracked.livingUnits.swap(livingUnits);
}

//-------------------------------------------------------------------------------------------------
static void updateTeams()
{
	TrackedTeamMap::iterator it = s_trackedTeams.begin();
	for (; it != s_trackedTeams.end(); ++it)
		it->second.isSeen = FALSE;

	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player* player = ThePlayerList->getNthPlayer(i);
		if (!isEnemyPlayer(player))
			continue;

		const Player::PlayerTeamList* prototypes = player->getPlayerTeams();
		for (Player::PlayerTeamList::const_iterator proto = prototypes->begin(); proto != prototypes->end(); ++proto)
		{
			for (DLINK_ITERATOR<Team> iter = (*proto)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
				updateTeam(*player, **proto, *iter.cur());
		}
	}

	// Teams that do not exist anymore.
	for (it = s_trackedTeams.begin(); it != s_trackedTeams.end();)
	{
		if (it->second.isSeen)
		{
			++it;
			continue;
		}
		if (it->second.isSpawned)
			endTeam(it->second);
		else if (it->second.wasQueued)
			s_teamHistories[it->second.prototypeID].lastEnd = TEAM_STATE_CANCELLED;
		s_trackedTeams.erase(it++);
	}
}

//-------------------------------------------------------------------------------------------------
void update()
{
	if (TheGameLogic->getFrame() % UPDATE_INTERVAL != 0 || !isEnabled())
		return;

	// Also covers units that were built after the cheat was switched on.
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player* player = ThePlayerList->getNthPlayer(i);
		PlayerCheats* cheats = getPlayerCheats(player);
		if (cheats && cheats->isInvincible)
			player->iterateObjects(makeInvincible, cheats);
	}

	updateTeams();
}

//-------------------------------------------------------------------------------------------------
static void describeBuilding(const TeamInQueue& queued, TeamReport& report)
{
	Int numCompleted = 0;
	Int numRequired = 0;
	Bool isInProduction = FALSE;
	const ThingTemplate* nextThing = nullptr;
	for (const WorkOrder* order = queued.m_workOrders; order; order = order->m_next)
	{
		numCompleted += order->m_numCompleted;
		numRequired += order->m_numRequired;
		if (order->m_factoryID != INVALID_ID)
			isInProduction = TRUE;
		else if (!nextThing && order->m_numCompleted < order->m_numRequired)
			nextThing = order->m_thing;
	}

	const char* prefix = queued.m_reinforcement ? "REINFORCING" : "BUILDING";
	if (isInProduction || !nextThing)
	{
		report.state = TEAM_STATE_BUILDING;
		report.stateText.format("%s %d/%d", prefix, numCompleted, numRequired);
	}
	else
	{
		report.state = TEAM_STATE_QUEUED;
		report.stateText.format("%s %d/%d: no free factory for %s", prefix, numCompleted, numRequired, nextThing->getName().str());
	}
}

//-------------------------------------------------------------------------------------------------
// Same search as AIPlayer::findFactory, which is not used here because it modifies the build list.
static Bool hasFactory(Player& player, const ThingTemplate* thing, Bool& isFree)
{
	Bool isFound = FALSE;
	for (BuildListInfo* info = player.getBuildList(); info; info = info->getNext())
	{
		Object* factory = TheGameLogic->findObjectByID(info->getObjectID());
		if (!factory || factory->getControllingPlayer() != &player)
			continue;
		if (factory->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || factory->testStatus(OBJECT_STATUS_SOLD))
			continue;
		ProductionUpdateInterface* production = factory->getProductionUpdateInterface();
		if (!production || !TheBuildAssistant->isPossibleToMakeUnit(factory, thing))
			continue;

		isFound = TRUE;
		if (production->getProductionCount() == 0)
			isFree = TRUE;
	}
	return isFound;
}

//-------------------------------------------------------------------------------------------------
static Bool isForDifficulty(const Script& script, GameDifficulty difficulty)
{
	switch (difficulty)
	{
		case DIFFICULTY_EASY: return script.isEasy();
		case DIFFICULTY_NORMAL: return script.isNormal();
		case DIFFICULTY_HARD: return script.isHard();
		default: return TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
// Finds the first reason why the AI does not build the team, with the checks of the AI. The condition
// script is not evaluated, because that could have side effects. It is what remains.
static void describeWaiting(Player& player, TeamPrototype& prototype, TeamReport& report)
{
	const TeamTemplateInfo& info = *prototype.getTemplateInfo();

	report.state = TEAM_STATE_SCRIPT_ONLY;
	if (info.m_productionCondition.isEmpty())
	{
		report.stateText = "NOT SPAWNED: only by script";
		return;
	}
	const Script* script = TheScriptEngine->findScriptByName(info.m_productionCondition);
	if (!script)
	{
		report.stateText.format("NEVER: script '%s' is missing", info.m_productionCondition.str());
		return;
	}
	if (!isForDifficulty(*script, player.getPlayerDifficulty()))
	{
		report.stateText.format("NEVER: '%s' is off in this difficulty", info.m_productionCondition.str());
		return;
	}

	report.state = TEAM_STATE_WAITING;
	if (!player.getCanBuildUnits())
	{
		report.stateText = "WAITING: side may not build units";
		return;
	}
	const Int numInstances = prototype.countTeamInstances();
	if (numInstances >= info.m_maxInstances)
	{
		report.stateText.format("WAITING: limit reached (%d/%d)", numInstances, info.m_maxInstances);
		return;
	}

	Bool isFactoryFree = FALSE;
	Int cost = 0;
	for (Int i = 0; i < info.m_numUnitsInfo; ++i)
	{
		const TCreateUnitsInfo& unitInfo = info.m_unitsInfo[i];
		const ThingTemplate* thing = TheThingFactory->findTemplate(unitInfo.unitThingName, FALSE);
		if (!thing)
			continue;
		if (!hasFactory(player, thing, isFactoryFree))
		{
			report.stateText.format("WAITING: no factory for %s", unitInfo.unitThingName.str());
			return;
		}
		cost += REAL_TO_INT(thing->calcCostToBuild(&player) * ((unitInfo.maxUnits + unitInfo.minUnits) / 2.0f));
	}
	cost = REAL_TO_INT(cost * TheAI->getAiData()->m_teamResourcesToBuild);
	const Int money = (Int)player.getMoney()->countMoney();
	if (money < cost)
		report.stateText.format("WAITING: money %d/%d", money, cost);
	else if (!isFactoryFree)
		report.stateText = "WAITING: factories are busy";
	else
		report.stateText.format("WAITING: turn or script '%s'", info.m_productionCondition.str());
}

//-------------------------------------------------------------------------------------------------
static void describeTeam(Player& player, TeamPrototype& prototype, const TeamHistory& history, TeamReport& report)
{
	if (const TeamInQueue* queued = findInBuildQueue(player, &prototype))
	{
		describeBuilding(*queued, report);
	}
	else if (findInReadyQueue(player, &prototype))
	{
		report.state = TEAM_STATE_GATHERING;
		report.stateText = "BUILT: gathering";
	}
	else if (report.numUnits > 0)
	{
		report.state = TEAM_STATE_ALIVE;
		report.stateText = "ALIVE";
	}
	else if (history.lastEnd == TEAM_STATE_COUNT)
	{
		describeWaiting(player, prototype, report);
	}
	else
	{
		describeWaiting(player, prototype, report);
		const Bool canBeRebuilt = report.state == TEAM_STATE_WAITING;
		const AsciiString waitingText = report.stateText;

		report.state = history.lastEnd;
		if (history.lastEnd == TEAM_STATE_DESTROYED)
			report.stateText = "DESTROYED";
		else if (history.lastEnd == TEAM_STATE_MERGED)
			report.stateText = "MERGED into another team";
		else
			report.stateText = "CANCELLED";

		if (canBeRebuilt)
		{
			report.stateText.concat(", ");
			report.stateText.concat(waitingText);
		}
	}
}

//-------------------------------------------------------------------------------------------------
static Bool hasUnitsToBuild(const TeamTemplateInfo& info)
{
	for (Int i = 0; i < info.m_numUnitsInfo; ++i)
	{
		if (info.m_unitsInfo[i].maxUnits > 0)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static bool isMoreInteresting(const TeamReport& a, const TeamReport& b)
{
	if (a.state != b.state)
		return a.state < b.state;
	const Int sideOrder = a.sideName.compare(b.sideName);
	return sideOrder != 0 ? sideOrder < 0 : a.teamName.compare(b.teamName) < 0;
}

//-------------------------------------------------------------------------------------------------
void getTeamReports(std::vector<TeamReport>& reports)
{
	reports.clear();
	if (!isEnabled())
		return;

	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player* player = ThePlayerList->getNthPlayer(i);
		if (!isEnemyPlayer(player))
			continue;

		const Player::PlayerTeamList* prototypes = player->getPlayerTeams();
		for (Player::PlayerTeamList::const_iterator it = prototypes->begin(); it != prototypes->end(); ++it)
		{
			TeamPrototype* prototype = *it;

			// The default team has everything that belongs to no other team, like the base.
			if (player->getDefaultTeam()->getPrototype() == prototype)
				continue;

			TeamHistory history;
			TeamHistoryMap::const_iterator historyIt = s_teamHistories.find(prototype->getID());
			if (historyIt != s_teamHistories.end())
				history = historyIt->second;

			if (history.numSpawned == 0 && !hasUnitsToBuild(*prototype->getTemplateInfo()))
				continue;

			TeamReport report;
			report.sideName = KEYNAME(player->getPlayerNameKey());
			report.teamName = prototype->getName();
			report.sideColor = player->getPlayerColor();
			report.numSpawned = history.numSpawned;
			report.numLost = history.numLost;

			std::vector<ObjectID> livingUnits;
			for (DLINK_ITERATOR<Team> iter = prototype->iterate_TeamInstanceList(); !iter.done(); iter.advance())
				collectLivingMembers(*iter.cur(), livingUnits);
			report.numUnits = (Int)livingUnits.size();

			describeTeam(*player, *prototype, history, report);
			reports.push_back(report);
		}
	}

	std::sort(reports.begin(), reports.end(), isMoreInteresting);
}

}

#endif // ENABLE_COOP_CAMPAIGN
