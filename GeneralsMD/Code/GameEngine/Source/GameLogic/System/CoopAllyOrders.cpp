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

// CoopAllyOrders.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Orders for the skirmish AI of coop computer players.

#include "GameLogic/CoopAllyOrders.h"

#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/Radar.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/AI.h"
#include "GameLogic/CoopAllyAI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameNetwork/GameInfo.h"

namespace CoopAllyOrders
{

static const UnsignedInt CHECK_FRAMES = LOGICFRAMES_PER_SECOND;
static const UnsignedInt CLEAR_FRAMES = 30 * LOGICFRAMES_PER_SECOND;	///< no enemy near an Attack point for this long: it is clear
static const UnsignedInt HOLD_FRAMES = 60 * LOGICFRAMES_PER_SECOND;	///< then the allies guard it this long
static const UnsignedInt COOLDOWN_FRAMES = 10 * LOGICFRAMES_PER_SECOND;	///< no new order before this time after one
static const Real CLEAR_RADIUS = 500.0f;		///< enemies this near the point of an Attack order keep it going
static const Real ARRIVED_RADIUS = 300.0f;	///< teams this near the point of an Attack order guard it instead

enum Phase
{
	PHASE_NONE,
	PHASE_ATTACK,	///< fighting their way to the point
	PHASE_HOLD,		///< guarding the point: Guard, Defend my base, and Attack once the point is clear
};

static Phase s_phase = PHASE_NONE;
static OrderType s_order = ORDER_FREE;
static Coord3D s_pos;
static UnsignedInt s_clearSinceFrame = 0;	///< 0 while enemies are near the point of an Attack order
static UnsignedInt s_holdUntilFrame = 0;		///< end of the guard after an Attack order, 0 if it has none
static UnsignedInt s_nextCheckFrame = 0;
static ObjectID s_beaconID = INVALID_ID;		///< the beacon at the point of the order
static UnsignedInt s_nextOrderFrame = 0;		///< the allies take no order before this frame

//-------------------------------------------------------------------------------------------------
void reset()
{
	s_phase = PHASE_NONE;
	s_order = ORDER_FREE;
	s_pos.zero();
	s_clearSinceFrame = 0;
	s_holdUntilFrame = 0;
	s_nextCheckFrame = 0;
	s_beaconID = INVALID_ID;
	s_nextOrderFrame = 0;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt getCooldownFramesLeft()
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	return frame < s_nextOrderFrame ? s_nextOrderFrame - frame : 0;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt getCooldownFrames()
{
	return COOLDOWN_FRAMES;
}

//-------------------------------------------------------------------------------------------------
static Player* findAlly(Int sideIndex)
{
	AsciiString sideName;
	CoopMapInfo::makeSideName(sideIndex + 1, sideName);
	if (!CoopAllyAI::isAllySide(sideName))
		return nullptr;
	Player* player = ThePlayerList->findPlayerWithNameKey(NAMEKEY(sideName));
	return player && player->isPlayerActive() ? player : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool hasAllies()
{
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		if (findAlly(sideIndex))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void sendOrder(OrderType order, const Coord3D& pos)
{
	if (!hasAllies() || (TheRecorder && TheRecorder->isPlaybackMode()))
		return;

	GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_COOP_ALLY_ORDER);
	msg->appendIntegerArgument(order);
	msg->appendLocationArgument(pos);
}

//-------------------------------------------------------------------------------------------------
static Real distance2D(const Coord3D& a, const Coord3D& b)
{
	return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y));
}

//-------------------------------------------------------------------------------------------------
static Bool isLiveObjectOf(const Object* obj, const Player& player)
{
	return obj->getControllingPlayer() == &player && !obj->isEffectivelyDead();
}

//-------------------------------------------------------------------------------------------------
/// The base of a human player: their command center, or the middle of their structures if they have none.
static Bool findBase(const Player& player, Coord3D& pos)
{
	Coord3D sum;
	sum.zero();
	Int count = 0;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!isLiveObjectOf(obj, player) || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		if (obj->isKindOf(KINDOF_COMMANDCENTER))
		{
			pos = *obj->getPosition();
			return TRUE;
		}
		sum.x += obj->getPosition()->x;
		sum.y += obj->getPosition()->y;
		++count;
	}
	if (count == 0)
		return FALSE;
	pos.x = sum.x / count;
	pos.y = sum.y / count;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// Units of the team that follow orders. Units in buildings and transports stay where they are, and
/// workers keep working.
static Bool isOrderableUnit(Object* obj)
{
	if (obj->isEffectivelyDead() || !obj->getAIUpdateInterface() || obj->getContainedBy())
		return FALSE;
	return !obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER);
}

//-------------------------------------------------------------------------------------------------
static Bool commandTeam(Team& team)
{
	Coord3D center;
	center.zero();
	Int count = 0;
	for (DLINK_ITERATOR<Object> iter = team.iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		if (!isOrderableUnit(iter.cur()))
			continue;
		center.x += iter.cur()->getPosition()->x;
		center.y += iter.cur()->getPosition()->y;
		++count;
	}
	if (count == 0)
		return FALSE;
	center.x /= count;
	center.y /= count;

	AIGroupPtr group = TheAI->createGroup();
	if (!group)
		return FALSE;
	for (DLINK_ITERATOR<Object> iter = team.iterate_TeamMemberList(); !iter.done(); iter.advance())
	{
		if (isOrderableUnit(iter.cur()))
			group->add(iter.cur());
	}

	Coord3D pos = s_pos;
	if (s_phase == PHASE_ATTACK && distance2D(center, pos) > ARRIVED_RADIUS)
		group->groupAttackMoveToPosition(&pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
	else
		group->groupGuardPosition(&pos, GUARDMODE_NORMAL, CMD_FROM_SCRIPT);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool redirectTeam(Team& team)
{
	if (s_phase == PHASE_NONE || !CoopAllyAI::isOrderableTeam(team))
		return FALSE;
	return commandTeam(team);
}

//-------------------------------------------------------------------------------------------------
static void commandAllies()
{
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		Player* ally = findAlly(sideIndex);
		if (!ally)
			continue;
		const Player::PlayerTeamList* teams = ally->getPlayerTeams();
		for (Player::PlayerTeamList::const_iterator it = teams->begin(); it != teams->end(); ++it)
		{
			for (DLINK_ITERATOR<Team> iter = (*it)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
			{
				if (CoopAllyAI::isOrderableTeam(*iter.cur()))
					commandTeam(*iter.cur());
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// The unit that obeys and costs the most to build, nullptr if none does.
static Object* findSpeaker()
{
	Object* speaker = nullptr;
	Int speakerCost = -1;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		Player* ally = findAlly(sideIndex);
		if (!ally)
			continue;
		const Player::PlayerTeamList* teams = ally->getPlayerTeams();
		for (Player::PlayerTeamList::const_iterator it = teams->begin(); it != teams->end(); ++it)
		{
			for (DLINK_ITERATOR<Team> iter = (*it)->iterate_TeamInstanceList(); !iter.done(); iter.advance())
			{
				if (!CoopAllyAI::isOrderableTeam(*iter.cur()))
					continue;
				for (DLINK_ITERATOR<Object> member = iter.cur()->iterate_TeamMemberList(); !member.done(); member.advance())
				{
					Object* obj = member.cur();
					if (!isOrderableUnit(obj))
						continue;
					const Int cost = obj->getTemplate()->calcCostToBuild(ally);
					if (cost > speakerCost)
					{
						speaker = obj;
						speakerCost = cost;
					}
				}
			}
		}
	}
	return speaker;
}

//-------------------------------------------------------------------------------------------------
static Bool isLocalHumanAllyOf(const Player& ally)
{
	Player* local = ThePlayerList->getLocalPlayer();
	return local && local != &ally && local->getPlayerType() == PLAYER_HUMAN
		&& ally.getRelationship(local->getDefaultTeam()) == ALLIES;
}

//-------------------------------------------------------------------------------------------------
static const AudioEventRTS* chooseVoice(const ThingTemplate& thing, Bool isTaskComplete)
{
	const AudioEventRTS* voice = nullptr;
	if (isTaskComplete)
		voice = thing.getVoiceTaskComplete();
	else if (s_order == ORDER_ATTACK)
		voice = thing.getVoiceAttack();
	else if (s_order == ORDER_GUARD || s_order == ORDER_DEFEND_BASE)
		voice = thing.getVoiceGuard();
	if (!voice || voice->getEventName().isEmpty())
		voice = thing.getVoiceMove();
	return voice;
}

//-------------------------------------------------------------------------------------------------
/// The most expensive unit that obeys answers the order. Its voice is for its own player only, so it is
/// played as the sound of the local player for the human allies.
static void speak(Bool isTaskComplete)
{
	Object* speaker = findSpeaker();
	if (!speaker || !TheAudio || !isLocalHumanAllyOf(*speaker->getControllingPlayer()))
		return;
	const AudioEventRTS* voice = chooseVoice(*speaker->getTemplate(), isTaskComplete);
	if (!voice || voice->getEventName().isEmpty())
		return;
	AudioEventRTS sound = *voice;
	sound.setPosition(speaker->getPosition());
	sound.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
	TheAudio->addAudioEvent(&sound);
}

//-------------------------------------------------------------------------------------------------
static void destroyBeacon()
{
	if (Object* beacon = TheGameLogic->findObjectByID(s_beaconID))
		TheGameLogic->destroyObject(beacon);
	s_beaconID = INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
static void hideBeacon(Object& beacon)
{
	Drawable* drawable = beacon.getDrawable();
	ClientUpdateModule** modules = drawable ? drawable->getClientUpdateModules() : nullptr;
	if (!modules)
		return;
	static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");
	for (; *modules; ++modules)
	{
		if ((*modules)->getModuleNameKey() == nameKeyClientUpdate)
			(*(BeaconClientUpdate**)modules)->hideBeacon();
	}
}

//-------------------------------------------------------------------------------------------------
/// A beacon of the first ally at the point of the order, with the name of the order. It belongs to the
/// ally, so it does not count against the beacons of the human player.
static void placeBeacon(Player* msgPlayer, const UnicodeString& text)
{
	destroyBeacon();
	Player* owner = nullptr;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS && !owner; ++sideIndex)
		owner = findAlly(sideIndex);
	const ThingTemplate* thing = owner && owner->getPlayerTemplate()
		? TheThingFactory->findTemplate(owner->getPlayerTemplate()->getBeaconTemplate()) : nullptr;
	if (!thing)
		return;

	Object* beacon = TheThingFactory->newObject(thing, owner->getDefaultTeam());
	beacon->setPosition(&s_pos);
	beacon->setProducer(nullptr);
	s_beaconID = beacon->getID();

	if (!isLocalHumanAllyOf(*owner) && !ThePlayerList->getLocalPlayer()->isPlayerObserver())
	{
		hideBeacon(*beacon);
		return;
	}
	if (Drawable* drawable = beacon->getDrawable())
	{
		UnicodeString caption = msgPlayer->getPlayerDisplayName();
		caption.concat(L": ");
		caption.concat(text);
		drawable->setCaptionText(caption);
	}
}

//-------------------------------------------------------------------------------------------------
static void announce(Player* player, const UnicodeString& text)
{
	UnicodeString line;
	if (player)
	{
		line = player->getPlayerDisplayName();
		line.concat(L": ");
	}
	line.concat(text);
	TheInGameUI->messageNoFormat(line);
}

//-------------------------------------------------------------------------------------------------
static void setFree(Player* player, const UnicodeString& text)
{
	s_phase = PHASE_NONE;
	s_order = ORDER_FREE;
	s_clearSinceFrame = 0;
	s_holdUntilFrame = 0;
	destroyBeacon();
	announce(player, text);
}

//-------------------------------------------------------------------------------------------------
void onOrderMessage(Player* msgPlayer, const GameMessage* msg)
{
	if (!msgPlayer || msg->getArgumentCount() < 2 || msgPlayer->getPlayerType() != PLAYER_HUMAN)
		return;
	const Int order = msg->getArgument(0)->integer;
	if (order < 0 || order >= ORDER_COUNT)
		return;

	// Only players on the side of the allies give them orders.
	Bool isAllied = FALSE;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS && !isAllied; ++sideIndex)
	{
		Player* ally = findAlly(sideIndex);
		isAllied = ally && ally->getRelationship(msgPlayer->getDefaultTeam()) == ALLIES;
	}
	if (!isAllied)
		return;

	// Too soon after the last order: only the player who sent it hears about it.
	if (getCooldownFramesLeft() > 0)
	{
		if (msgPlayer == ThePlayerList->getLocalPlayer())
			announce(nullptr, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderTooSoon", L"Allies: still busy with the last order"));
		return;
	}
	s_nextOrderFrame = TheGameLogic->getFrame() + COOLDOWN_FRAMES;

	Coord3D pos = msg->getArgument(1)->location;
	UnicodeString beaconText;
	switch (order)
	{
		case ORDER_FREE:
			setFree(msgPlayer, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderFree", L"Allies, follow your own plan"));
			speak(FALSE);
			return;

		case ORDER_DEFEND_BASE:
			if (!findBase(*msgPlayer, pos))
				return;
			s_phase = PHASE_HOLD;
			announce(msgPlayer, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderDefend", L"Allies, defend my base"));
			beaconText = TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyBeaconDefend", L"Defend my base");
			break;

		case ORDER_GUARD:
			s_phase = PHASE_HOLD;
			announce(msgPlayer, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderGuard", L"Allies, guard this area"));
			beaconText = TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyBeaconGuard", L"Guard here");
			break;

		case ORDER_ATTACK:
			s_phase = PHASE_ATTACK;
			announce(msgPlayer, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderAttack", L"Allies, attack here"));
			beaconText = TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyBeaconAttack", L"Attack here");
			break;
	}

	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	if (TheRadar)
		TheRadar->createEvent(&pos, RADAR_EVENT_BEACON_PULSE, 6.0f);
	s_order = (OrderType)order;
	s_pos = pos;
	s_clearSinceFrame = 0;
	s_holdUntilFrame = 0;
	placeBeacon(msgPlayer, beaconText);
	commandAllies();
	speak(FALSE);
}

//-------------------------------------------------------------------------------------------------
Bool onRemoveBeacon(Player* msgPlayer, Object* beacon)
{
	if (!msgPlayer || !beacon || s_beaconID == INVALID_ID || beacon->getID() != s_beaconID)
		return FALSE;
	if (msgPlayer->getPlayerType() != PLAYER_HUMAN || beacon->getControllingPlayer()->getRelationship(msgPlayer->getDefaultTeam()) != ALLIES)
		return FALSE;
	// Removing the beacon works during the wait too, and like Free it starts a new one.
	s_nextOrderFrame = TheGameLogic->getFrame() + COOLDOWN_FRAMES;
	setFree(msgPlayer, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyOrderFree", L"Allies, follow your own plan"));
	speak(FALSE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Bool hasEnemyNear(const Coord3D& pos)
{
	Player* allies[MAX_SLOTS];
	Int numAllies = 0;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		if (Player* ally = findAlly(sideIndex))
			allies[numAllies++] = ally;
	}

	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || distance2D(*obj->getPosition(), pos) > CLEAR_RADIUS)
			continue;
		if (!obj->isKindOf(KINDOF_STRUCTURE) && !obj->getAIUpdateInterface())
			continue;
		for (Int i = 0; i < numAllies; ++i)
		{
			if (allies[i]->getRelationship(obj->getTeam()) == ENEMIES)
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void update()
{
	if (s_order != ORDER_ATTACK || !TheGameInfo)
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_nextCheckFrame)
		return;
	s_nextCheckFrame = frame + CHECK_FRAMES;

	if (!hasAllies())
	{
		reset();
		return;
	}

	if (s_phase == PHASE_HOLD)
	{
		if (frame >= s_holdUntilFrame)
			setFree(nullptr, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyBackToPlan", L"Allies: going back to our own plan"));
		return;
	}

	if (hasEnemyNear(s_pos))
	{
		s_clearSinceFrame = 0;
		return;
	}
	if (s_clearSinceFrame == 0)
	{
		s_clearSinceFrame = frame;
		return;
	}
	if (frame < s_clearSinceFrame + CLEAR_FRAMES)
		return;

	s_phase = PHASE_HOLD;
	s_holdUntilFrame = frame + HOLD_FRAMES;
	announce(nullptr, TheGameText->FETCH_OR_SUBSTITUTE("GUI:CoopAllyAreaClear", L"Allies: area clear, holding it"));
	commandAllies();
	speak(TRUE);
}

}

#endif // ENABLE_COOP_CAMPAIGN
