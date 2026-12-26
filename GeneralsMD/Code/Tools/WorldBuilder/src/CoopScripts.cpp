/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

// CoopScripts.cpp

#include "StdAfx.h"
#include "WorldBuilder.h"
#include "WorldBuilderDoc.h"
#include "CoopFiles.h"
#include "CoopScripts.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/Scripts.h"
#include "ScriptDialog.h"
#include "playerlistdlg.h"
#include "Common/MapObject.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"

typedef std::vector<AsciiString> NameVec;

static Bool contains(const NameVec& names, const AsciiString& name)
{
	for (size_t i = 0; i < names.size(); i++)
	{
		if (names[i] == name)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
// Names
//-------------------------------------------------------------------------------------------------

AsciiString CoopScripts::playerName(Int coopIndex)
{
	AsciiString name;
	name.format("CoopPlayer%d", coopIndex);
	return name;
}

static AsciiString defaultTeam(Int coopIndex)
{
	AsciiString name("team");
	name.concat(CoopScripts::playerName(coopIndex));
	return name;
}

// For things that need a name of their own per player.
static AsciiString nameForPlayer(const AsciiString& name, Int coopIndex)
{
	AsciiString result(name);
	result.concat("_");
	result.concat(CoopScripts::playerName(coopIndex));
	return result;
}

// Is this a name made by nameForPlayer() for that player?
static Bool isNameForPlayer(const AsciiString& name, Int coopIndex)
{
	const AsciiString suffix = nameForPlayer(AsciiString(""), coopIndex);
	return name.getLength() > suffix.getLength() &&
		strcmp(name.str() + name.getLength() - suffix.getLength(), suffix.str()) == 0;
}

// Is this a name made by nameForPlayer()?
static Bool isNameForPlayer(const AsciiString& name)
{
	for (Int i = 1; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		if (isNameForPlayer(name, i))
			return true;
	}
	return false;
}

static Int coopIndexOfPlayer(const AsciiString& name)
{
	for (Int i = 1; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		if (name == CoopScripts::playerName(i))
			return i;
	}
	return 0;
}

static Int coopIndexOfDefaultTeam(const AsciiString& name)
{
	for (Int i = 1; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		if (name == defaultTeam(i))
			return i;
	}
	return 0;
}

// The coop player that owns a team made by the map maker, 0 for default teams and other owners.
static Int coopOwnerOfTeam(SidesList& sides, const AsciiString& teamName)
{
	if (teamName.isEmpty() || coopIndexOfDefaultTeam(teamName))
		return 0;
	TeamsInfo *team = sides.findTeamInfo(teamName);
	return team ? coopIndexOfPlayer(team->getDict()->getAsciiString(TheKey_teamOwner)) : 0;
}

//-------------------------------------------------------------------------------------------------
// Players
//-------------------------------------------------------------------------------------------------

Int CoopScripts::countPlayers(SidesList& sides)
{
	Int count = 0;
	while (count < MAX_COOP_PLAYERS && sides.findSideInfo(playerName(count + 1)) != NULL)
		count++;
	return count;
}

static void getNames(Dict *d, NameKeyType key, NameVec& names)
{
	AsciiString list = d->getAsciiString(key);
	AsciiString token;
	names.clear();
	while (list.nextToken(&token))
		names.push_back(token);
}

// Adds a player to an allies or enemies list, unless one of the lists already has it.
static Int addRelation(SidesInfo *side, NameKeyType key, const AsciiString& name, Bool apply)
{
	NameVec allies, enemies;
	getNames(side->getDict(), TheKey_playerAllies, allies);
	getNames(side->getDict(), TheKey_playerEnemies, enemies);
	if (contains(allies, name) || contains(enemies, name))
		return 0;
	if (apply)
	{
		AsciiString list = side->getDict()->getAsciiString(key);
		if (!list.isEmpty())
			list.concat(" ");
		list.concat(name);
		side->getDict()->setAsciiString(key, list);
	}
	return 1;
}

Int CoopScripts::fixAlliances(SidesList& sides, Bool apply)
{
	const Int count = countPlayers(sides);
	NameKeyType keys[2];
	keys[0] = TheKey_playerAllies;
	keys[1] = TheKey_playerEnemies;
	Int added = 0;
	Int i, j, k;
	for (i = 2; i <= count; i++)
	{
		SidesInfo *side = sides.findSideInfo(playerName(i));
		for (k = 0; k < 2; k++)
		{
			// regard others like the first coop player does.
			NameVec names;
			getNames(sides.findSideInfo(playerName(1))->getDict(), keys[k], names);
			for (size_t n = 0; n < names.size(); n++)
			{
				if (!coopIndexOfPlayer(names[n]))
					added += addRelation(side, keys[k], names[n], apply);
			}

			// be regarded like the first coop player.
			for (j = 0; j < sides.getNumSides(); j++)
			{
				SidesInfo *other = sides.getSideInfo(j);
				AsciiString otherName = other->getDict()->getAsciiString(TheKey_playerName);
				if (otherName.isEmpty() || coopIndexOfPlayer(otherName))
					continue;
				getNames(other->getDict(), keys[k], names);
				if (contains(names, playerName(1)))
					added += addRelation(other, keys[k], playerName(i), apply);
			}
		}
	}

	for (i = 1; i <= count; i++)
	{
		for (j = 1; j <= count; j++)
		{
			if (i != j)
				added += addRelation(sides.findSideInfo(playerName(i)), TheKey_playerAllies, playerName(j), apply);
		}
	}
	return added;
}

Bool CoopScripts::setUpPlayers(SidesList& sides, Int count, AsciiString& error)
{
	static const Int colors[MAX_COOP_PLAYERS] =
		{ 0xFF0000, 0x0080FF, 0x00C000, 0xFF8000, 0xFFFF00, 0xA040FF, 0x00FFFF, 0xFF80C0 };

	SidesInfo *first = sides.findSideInfo(playerName(1));
	if (first == NULL)
	{
		error = "The map has no player named CoopPlayer1.\n\n"
			"Open the Player List, select the player of the mission and use Set Name to rename it to CoopPlayer1.";
		return false;
	}

	Int i;
	Int missing = 0;
	for (i = 2; i <= count; i++)
	{
		if (sides.findSideInfo(playerName(i)) != NULL)
			continue;
		missing++;
		if (sides.findTeamInfo(playerName(i)) != NULL || sides.findTeamInfo(defaultTeam(i)) != NULL)
		{
			error.format("There already is a team with the name of %s. Rename that team first.", playerName(i).str());
			return false;
		}
	}

	// Same limit as the player list, which keeps one free for the observer.
	if (sides.getNumSides() + missing > MAX_PLAYER_COUNT - 1)
	{
		error.format("The map has %d players and only %d are possible, so there is no room for %d more.",
			sides.getNumSides(), MAX_PLAYER_COUNT - 1, missing);
		return false;
	}

	first->getDict()->setBool(TheKey_playerIsHuman, true);
	const Dict firstDict = *first->getDict();
	for (i = 2; i <= count; i++)
	{
		if (sides.findSideInfo(playerName(i)) != NULL)
			continue;

		Dict d = firstDict;
		UnicodeString displayName;
		displayName.format(L"Coop Player %d", i);
		d.setAsciiString(TheKey_playerName, playerName(i));
		d.setUnicodeString(TheKey_playerDisplayName, displayName);
		d.setBool(TheKey_playerIsHuman, true);
		d.setInt(TheKey_playerColor, colors[i - 1]);
		d.setAsciiString(TheKey_playerAllies, AsciiString(""));
		d.setAsciiString(TheKey_playerEnemies, AsciiString(""));
		sides.addSide(&d);

		// a new side has no script list, but the script dialog relies on every side having one.
		SidesInfo *side = sides.findSideInfo(playerName(i));
		if (side->getScriptList() == NULL)
			side->setScriptList(newInstance(ScriptList));
	}

	fixAlliances(sides, true);
	sides.validateSides();	// adds the default teams
	addEmptySlotScripts(sides, true);
	return true;
}

//-------------------------------------------------------------------------------------------------
// Objects of the players
//-------------------------------------------------------------------------------------------------

// Counts the objects on the map for each side.
static void countObjects(SidesList& sides, std::vector<Int>& buildings, std::vector<Int>& others)
{
	buildings.assign(sides.getNumSides(), 0);
	others.assign(sides.getNumSides(), 0);
	for (MapObject *object = MapObject::getFirstMapObject(); object; object = object->getNext())
	{
		const ThingTemplate *thing = object->getThingTemplate();
		if (thing == NULL || object->isWaypoint() || object->isLight() || object->isScorch())
			continue;
		Bool exists = false;
		const AsciiString teamName = object->getProperties()->getAsciiString(TheKey_originalOwner, &exists);
		TeamsInfo *team = exists ? sides.findTeamInfo(teamName) : NULL;
		Int side = -1;
		if (team == NULL || sides.findSideInfo(team->getDict()->getAsciiString(TheKey_teamOwner), &side) == NULL || side < 0)
			continue;
		if (thing->isKindOf(KINDOF_STRUCTURE))
			buildings[side]++;
		else
			others[side]++;
	}
}

// Does the team create units when a script builds it or brings it in as reinforcement?
static Bool hasUnitsInTeam(TeamsInfo *team)
{
	const NameKeyType types[] = { TheKey_teamUnitType1, TheKey_teamUnitType2, TheKey_teamUnitType3,
		TheKey_teamUnitType4, TheKey_teamUnitType5, TheKey_teamUnitType6, TheKey_teamUnitType7 };
	const NameKeyType counts[] = { TheKey_teamUnitMaxCount1, TheKey_teamUnitMaxCount2, TheKey_teamUnitMaxCount3,
		TheKey_teamUnitMaxCount4, TheKey_teamUnitMaxCount5, TheKey_teamUnitMaxCount6, TheKey_teamUnitMaxCount7 };
	for (Int i = 0; i < sizeof(types) / sizeof(types[0]); i++)
	{
		Bool exists = false;
		const AsciiString type = team->getDict()->getAsciiString(types[i], &exists);
		if (!exists || type.isEmpty())
			continue;
		const Int count = team->getDict()->getInt(counts[i], &exists);
		if (exists && count > 0)
			return true;
	}
	return false;
}

AsciiString CoopScripts::findPlayersWithoutUnits(SidesList& sides)
{
	std::vector<Int> buildings, others;
	countObjects(sides, buildings, others);

	AsciiString result;
	const Int numPlayers = countPlayers(sides);
	for (Int i = 1; i <= numPlayers; i++)
	{
		Int side = -1;
		sides.findSideInfo(playerName(i), &side);
		Bool hasUnits = side >= 0 && buildings[side] + others[side] > 0;
		for (Int t = 0; t < sides.getNumTeams() && !hasUnits; t++)
		{
			TeamsInfo *team = sides.getTeamInfo(t);
			if (team->getDict()->getAsciiString(TheKey_teamOwner) == playerName(i))
				hasUnits = hasUnitsInTeam(team);
		}
		if (hasUnits)
			continue;
		if (!result.isEmpty())
			result.concat(", ");
		result.concat(playerName(i));
	}
	return result;
}

//-------------------------------------------------------------------------------------------------
// Parameters
//-------------------------------------------------------------------------------------------------

static Bool sameParameter(Parameter *a, Parameter *b)
{
	if (a->getParameterType() != b->getParameterType())
		return false;
	if (a->getParameterType() == Parameter::COORD3D)
	{
		Coord3D posA, posB;
		a->getCoord3D(&posA);
		b->getCoord3D(&posB);
		return posA.x == posB.x && posA.y == posB.y && posA.z == posB.z;
	}
	return a->getInt() == b->getInt() && a->getReal() == b->getReal() && a->getString() == b->getString();
}

// Conditions and actions have the same functions for their parameters, but no common base class.
template <class T> Int refersTo(T *item, Int coopIndex)
{
	Int count = 0;
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm == NULL)
			continue;
		if (parm->getParameterType() == Parameter::SIDE && parm->getString() == CoopScripts::playerName(coopIndex))
			count++;
		else if (parm->getParameterType() == Parameter::TEAM && parm->getString() == defaultTeam(coopIndex))
			count++;
	}
	return count;
}

template <class T> Bool refersToOthers(T *item)
{
	for (Int i = 2; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		if (refersTo(item, i) > 0)
			return true;
	}
	return false;
}

template <class T> Bool refersToLocalPlayer(T *item)
{
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm && parm->getParameterType() == Parameter::SIDE && parm->getString() == LOCAL_PLAYER)
			return true;
	}
	return false;
}

template <class T> void replaceFirstPlayer(T *item, Int coopIndex)
{
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm == NULL)
			continue;
		if (parm->getParameterType() == Parameter::SIDE && parm->getString() == CoopScripts::playerName(1))
			parm->friend_setString(CoopScripts::playerName(coopIndex));
		else if (parm->getParameterType() == Parameter::TEAM && parm->getString() == defaultTeam(1))
			parm->friend_setString(defaultTeam(coopIndex));
	}
}

template <class T> Bool sameParameters(T *a, T *b)
{
	if (a->getNumParameters() != b->getNumParameters())
		return false;
	for (Int i = 0; i < a->getNumParameters(); i++)
	{
		Parameter *parmA = a->getParameter(i);
		Parameter *parmB = b->getParameter(i);
		if (parmA == NULL || parmB == NULL)
		{
			if (parmA != parmB)
				return false;
		}
		else if (!sameParameter(parmA, parmB))
			return false;
	}
	return true;
}

template <class T> void copyParameters(T *to, T *from)
{
	for (Int i = 0; i < from->getNumParameters() && i < to->getNumParameters(); i++)
	{
		if (to->getParameter(i) && from->getParameter(i))
			*to->getParameter(i) = *from->getParameter(i);
	}
}

// Reasons to look at a condition or action that does not name CoopPlayer1 itself.
template <class T> Bool isIndirectReference(SidesList& sides, T *item, Bool ownedByCoop, AsciiString& reason)
{
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm == NULL)
			continue;
		if (parm->getParameterType() == Parameter::SIDE)
		{
			if (ownedByCoop && parm->getString() == THIS_PLAYER)
			{
				reason = "<This Player> only means the coop player that owns this script";
				return true;
			}
		}
		else if (parm->getParameterType() == Parameter::TEAM && !isNameForPlayer(parm->getString()))
		{
			const Int owner = coopOwnerOfTeam(sides, parm->getString());
			if (owner)
			{
				reason.format("Team '%s' only belongs to %s", parm->getString().str(), CoopScripts::playerName(owner).str());
				return true;
			}
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
// Conditions
//-------------------------------------------------------------------------------------------------

enum ConditionRule
{
	ANY_PLAYER,		///< it is enough if one coop player fulfils it
	ALL_PLAYERS,	///< "has nothing left" kind of conditions, must be true for every coop player
	UNCLEAR
};

// Does comparing a number of things with this mean "has (almost) none of it"?
static Bool comparesForNone(Condition *cond)
{
	Int comparison = -1;
	Int value = 0;
	for (Int i = 0; i < cond->getNumParameters(); i++)
	{
		Parameter *parm = cond->getParameter(i);
		if (parm->getParameterType() == Parameter::COMPARISON)
			comparison = parm->getInt();
		else if (parm->getParameterType() == Parameter::INT)
			value = parm->getInt();
	}
	return comparison == Parameter::LESS_THAN || comparison == Parameter::LESS_EQUAL ||
		(comparison == Parameter::EQUAL && value == 0);
}

static ConditionRule getConditionRule(Condition *cond)
{
	switch (cond->getConditionType())
	{
		case Condition::PLAYER_ALL_DESTROYED:
		case Condition::PLAYER_ALL_BUILDFACILITIES_DESTROYED:
		case Condition::PLAYER_HAS_N_OR_FEWER_BUILDINGS:
		case Condition::PLAYER_HAS_N_OR_FEWER_FACTION_BUILDINGS:
		case Condition::SKIRMISH_PLAYER_IS_OUTSIDE_AREA:
		case Condition::TEAM_DESTROYED:
		case Condition::TEAM_OUTSIDE_AREA_ENTIRELY:
			return ALL_PLAYERS;

		case Condition::PLAYER_HAS_OBJECT_COMPARISON:
		case Condition::PLAYER_HAS_COMPARISON_UNIT_TYPE_IN_TRIGGER_AREA:
		case Condition::PLAYER_HAS_COMPARISON_UNIT_KIND_IN_TRIGGER_AREA:
		case Condition::SKIRMISH_VALUE_IN_AREA:
		case Condition::SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED:
		case Condition::SKIRMISH_PLAYER_HAS_COMPARISON_CAPTURED_UNITS:
			return comparesForNone(cond) ? ALL_PLAYERS : ANY_PLAYER;

		// "Everyone has to be there" could wait for a coop player that is already dead.
		case Condition::TEAM_INSIDE_AREA_ENTIRELY:
		case Condition::TEAM_ENTERED_AREA_ENTIRELY:
		case Condition::TEAM_EXITED_AREA_ENTIRELY:
		case Condition::TEAM_ALL_HAS_OBJECT_STATUS:
		case Condition::TEAM_STATE_IS:
		case Condition::TEAM_STATE_IS_NOT:
		case Condition::MISSION_ATTEMPTS:
		case Condition::START_POSITION_IS:
		case Condition::SKIRMISH_NAMED_AREA_EXIST:
			return UNCLEAR;

		default:
			return ANY_PLAYER;
	}
}

static Condition *copyCondition(Condition *cond)
{
	// not duplicate(), that one copies the rest of the list too.
	Condition *copy = newInstance(Condition)(cond->getConditionType());
	copyParameters(copy, cond);
	return copy;
}

static Bool sameCondition(Condition *a, Condition *b)
{
	return a->getConditionType() == b->getConditionType() && sameParameters(a, b);
}

static Bool sameGroup(OrCondition *a, OrCondition *b)
{
	Condition *condA = a->getFirstAndCondition();
	Condition *condB = b->getFirstAndCondition();
	while (condA && condB && sameCondition(condA, condB))
	{
		condA = condA->getNext();
		condB = condB->getNext();
	}
	return condA == NULL && condB == NULL;
}

// Returns a condition that makes it unclear how to extend this group, or NULL if there is none.
static Condition *findUnclearCondition(OrCondition *group)
{
	Bool testsFirst = false;
	Condition *testsOther = NULL;
	for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
	{
		const Bool first = refersTo(cond, 1) > 0;
		const Bool others = refersToOthers(cond);
		const ConditionRule rule = getConditionRule(cond);
		if (first && (others || rule == UNCLEAR))
			return cond;
		if (rule == ANY_PLAYER)
		{
			if (first)
				testsFirst = true;
			if (others)
				testsOther = cond;
		}
	}
	// the map maker already combined several coop players here.
	return testsFirst ? testsOther : NULL;
}

// The group as it has to be for another coop player. "All players" conditions are the same for everyone.
static OrCondition *makeGroupForPlayer(OrCondition *group, Int coopIndex)
{
	OrCondition *newGroup = newInstance(OrCondition);
	Condition *tail = NULL;
	for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
	{
		Condition *copy = copyCondition(cond);
		if (getConditionRule(cond) == ANY_PLAYER)
			replaceFirstPlayer(copy, coopIndex);
		if (tail)
			tail->setNextCondition(copy);
		else
			newGroup->setFirstAndCondition(copy);
		tail = copy;
	}
	return newGroup;
}

// All players: put the same condition for the others into the same "and" list.
static Int extendAllPlayers(OrCondition *group, Int numPlayers, Bool apply)
{
	Int added = 0;
	for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
	{
		if (getConditionRule(cond) != ALL_PLAYERS || refersTo(cond, 1) == 0)
			continue;
		Condition *after = cond;
		for (Int i = 2; i <= numPlayers; i++)
		{
			Condition *copy = copyCondition(cond);
			replaceFirstPlayer(copy, i);
			Condition *existing = group->getFirstAndCondition();
			while (existing && !sameCondition(existing, copy))
				existing = existing->getNext();
			if (existing == NULL)
				added++;
			if (existing == NULL && apply)
			{
				copy->setNextCondition(after->getNext());
				after->setNextCondition(copy);
				after = copy;
			}
			else
				copy->deleteInstance();
		}
	}
	return added;
}

// Any player: repeat the whole "and" list as another "or", so that one player has to fulfil all of it.
static Int extendAnyPlayer(Script *script, OrCondition *group, Int numPlayers, Bool apply)
{
	Bool needed = false;
	for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
	{
		if (getConditionRule(cond) == ANY_PLAYER && refersTo(cond, 1) > 0)
			needed = true;
	}
	if (!needed)
		return 0;

	Int added = 0;
	OrCondition *after = group;
	for (Int i = 2; i <= numPlayers; i++)
	{
		OrCondition *copy = makeGroupForPlayer(group, i);
		OrCondition *existing = script->getOrCondition();
		while (existing && !sameGroup(existing, copy))
			existing = existing->getNextOrCondition();
		if (existing == NULL)
			added++;
		if (existing == NULL && apply)
		{
			copy->setNextOrCondition(after->getNextOrCondition());
			after->setNextOrCondition(copy);
			after = copy;
		}
		else
			copy->deleteInstance();
	}
	return added;
}

// Returns the number of conditions and condition groups that are (or would be) added.
static Int extendConditions(Script *script, Int numPlayers, Bool apply)
{
	Int added = 0;
	OrCondition *group;
	for (group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		if (findUnclearCondition(group) == NULL)
			added += extendAllPlayers(group, numPlayers, apply);
	}
	for (group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		if (findUnclearCondition(group) == NULL)
			added += extendAnyPlayer(script, group, numPlayers, apply);
	}
	return added;
}

//-------------------------------------------------------------------------------------------------
// Actions
//-------------------------------------------------------------------------------------------------

enum ActionRule
{
	NOT_COOP,			///< has nothing to do with a coop player
	COPY_IT,			///< repeat it for each coop player
	GIVES_STUFF,
	CHECK_IT
};

// The parameter that says who gets the units of this action, or -1 if it doesn't give any to a coop player.
static Int getReceiverParameter(SidesList& sides, ScriptAction *action, Int *receiver)
{
	Int index = -1;
	switch (action->getActionType())
	{
		case ScriptAction::CREATE_REINFORCEMENT_TEAM:
		case ScriptAction::BUILD_TEAM:
			index = 0;
			break;
		case ScriptAction::TEAM_TRANSFER_TO_PLAYER:
		case ScriptAction::NAMED_TRANSFER_OWNERSHIP_PLAYER:
		case ScriptAction::PLAYER_TRANSFER_OWNERSHIP_PLAYER:
		case ScriptAction::CREATE_OBJECT:
		case ScriptAction::CREATE_UNNAMED_ON_TEAM_AT_WAYPOINT:
			index = 1;
			break;
		case ScriptAction::CREATE_NAMED_ON_TEAM_AT_WAYPOINT:
		case ScriptAction::UNIT_SPAWN_NAMED_LOCATION_ORIENTATION:
			index = 2;
			break;
		default:
			return -1;
	}

	Parameter *parm = action->getParameter(index);
	if (parm == NULL)
		return -1;
	if (parm->getParameterType() == Parameter::SIDE)
		*receiver = coopIndexOfPlayer(parm->getString());
	else
	{
		*receiver = coopIndexOfDefaultTeam(parm->getString());
		if (*receiver == 0)
			*receiver = coopOwnerOfTeam(sides, parm->getString());
	}
	if (*receiver == 0)
		return -1;

	// one coop player handing everything to another is not a present.
	if (action->getActionType() == ScriptAction::PLAYER_TRANSFER_OWNERSHIP_PLAYER &&
			coopIndexOfPlayer(action->getParameter(0)->getString()))
		return -1;
	return index;
}

// What is given away: the team or unit that changes its owner, or the team that units are created on.
static AsciiString getGiftName(ScriptAction *action, Int receiverParameter)
{
	if (action->getParameter(receiverParameter)->getParameterType() == Parameter::SIDE)
		return action->getParameter(0)->getString();
	return action->getParameter(receiverParameter)->getString();
}

// Does it give everything of one coop player to another?
static Bool isHandOver(ScriptAction *action)
{
	return action->getActionType() == ScriptAction::PLAYER_TRANSFER_OWNERSHIP_PLAYER &&
		coopIndexOfPlayer(action->getParameter(0)->getString()) != 0 &&
		coopIndexOfPlayer(action->getParameter(1)->getString()) != 0;
}

static ActionRule getActionRule(SidesList& sides, ScriptAction *action, const NameVec& reveals, Bool ownedByCoop, AsciiString& reason)
{
	Int receiver = 0;
	if (getReceiverParameter(sides, action, &receiver) >= 0)
		return GIVES_STUFF;

	if (action->getActionType() == ScriptAction::MAP_UNDO_REVEAL_PERMANENTLY_AT_WAYPOINT)
		return contains(reveals, action->getParameter(0)->getString()) ? COPY_IT : NOT_COOP;

	// The script for an empty slot
	if (isHandOver(action))
		return NOT_COOP;

	if (refersTo(action, 1) == 0)
		return isIndirectReference(sides, action, ownedByCoop, reason) ? CHECK_IT : NOT_COOP;

	if (refersTo(action, 1) > 1 || refersToOthers(action))
	{
		reason = "Is about more than one coop player";
		return CHECK_IT;
	}

	switch (action->getActionType())
	{
		case ScriptAction::TEAM_ATTACK_TEAM:
		case ScriptAction::NAMED_ATTACK_TEAM:
			if (action->getParameter(0)->getString() == defaultTeam(1))
				return COPY_IT;
			reason = "A team can only attack one target, a copy would replace the first order";
			return CHECK_IT;

		case ScriptAction::TEAM_MERGE_INTO_TEAM:
		case ScriptAction::PLAYER_CREATE_TEAM_FROM_CAPTURED_UNITS:
		case ScriptAction::TEAM_COLLECT_NEARBY_FOR_TEAM:
		case ScriptAction::RECRUIT_TEAM:
			reason = "Moves units between teams";
			return CHECK_IT;

		case ScriptAction::TEAM_GARRISON_SPECIFIC_BUILDING:
		case ScriptAction::TEAM_ENTER_NAMED:
		case ScriptAction::PLAYER_REPAIR_NAMED_STRUCTURE:
		case ScriptAction::OBJECT_FORCE_SELECT:
			reason = "There is only one target for all coop players";
			return CHECK_IT;

		case ScriptAction::AI_PLAYER_BUILD_SUPPLY_CENTER:
		case ScriptAction::AI_PLAYER_BUILD_TYPE_NEAREST_TEAM:
		case ScriptAction::AI_PLAYER_BUILD_UPGRADE:
		case ScriptAction::SKIRMISH_FIRE_SPECIAL_POWER_AT_MOST_COST:
		case ScriptAction::SKIRMISH_WAIT_FOR_COMMANDBUTTON_AVAILABLE_ALL:
		case ScriptAction::SKIRMISH_WAIT_FOR_COMMANDBUTTON_AVAILABLE_PARTIAL:
			reason = "Is meant for computer players";
			return CHECK_IT;

		default:
			return COPY_IT;
	}
}

static ScriptAction *copyAction(ScriptAction *action)
{
	// not duplicate(), that one copies the rest of the list too.
	ScriptAction *copy = newInstance(ScriptAction)(action->getActionType());
	copyParameters(copy, action);
	return copy;
}

static ScriptAction *makeActionForPlayer(ScriptAction *action, Int coopIndex)
{
	ScriptAction *copy = copyAction(action);
	replaceFirstPlayer(copy, coopIndex);

	// The game ignores a permanent reveal if there already is one with the same name.
	for (Int i = 0; i < copy->getNumParameters(); i++)
	{
		Parameter *parm = copy->getParameter(i);
		if (parm && parm->getParameterType() == Parameter::REVEALNAME)
			parm->friend_setString(nameForPlayer(parm->getString(), coopIndex));
	}
	return copy;
}

// Adds the new action behind the given one, unless there already is one like it. Takes the new action.
static Bool insertAction(ScriptAction *list, ScriptAction **after, ScriptAction *action, Bool apply)
{
	ScriptAction *existing = list;
	while (existing && !(existing->getActionType() == action->getActionType() && sameParameters(existing, action)))
		existing = existing->getNext();

	if (existing == NULL && apply)
	{
		action->setNextAction((*after)->getNext());
		(*after)->setNextAction(action);
		*after = action;
	}
	else
		action->deleteInstance();
	return existing == NULL;
}

// Repeats one action for the other coop players, if it can be. Returns the number of actions that are (or
// would be) added.
static Int extendAction(SidesList& sides, ScriptAction *list, ScriptAction *action, const NameVec& reveals, Int numPlayers, Bool apply)
{
	Int added = 0;
	AsciiString reason;
	if (getActionRule(sides, action, reveals, false, reason) != COPY_IT)
		return 0;
	ScriptAction *after = action;
	for (Int i = 2; i <= numPlayers; i++)
	{
		if (insertAction(list, &after, makeActionForPlayer(action, i), apply))
			added++;
	}
	return added;
}

static Int extendActions(SidesList& sides, ScriptAction *list, const NameVec& reveals, Int numPlayers, Bool apply)
{
	Int added = 0;
	for (ScriptAction *action = list; action; action = action->getNext())
		added += extendAction(sides, list, action, reveals, numPlayers, apply);
	return added;
}

//-------------------------------------------------------------------------------------------------
// Scripts
//-------------------------------------------------------------------------------------------------

static const char *const EMPTY_SLOT_FOLDER = "Coop Empty Slots";

struct ScriptPlace
{
	Script *m_script;
	Int m_side;
	AsciiString m_location;
};
typedef std::vector<ScriptPlace> ScriptPlaceVec;

static void addScripts(Script *script, Int side, const AsciiString& location, ScriptPlaceVec& places)
{
	for (; script; script = script->getNext())
	{
		ScriptPlace place;
		place.m_script = script;
		place.m_side = side;
		place.m_location = location;
		places.push_back(place);
	}
}

static void getAllScripts(SidesList& sides, ScriptPlaceVec& places)
{
	for (Int i = 0; i < sides.getNumSides(); i++)
	{
		ScriptList *list = sides.getSideInfo(i)->getScriptList();
		if (list == NULL)
			continue;
		AsciiString player = sides.getSideInfo(i)->getDict()->getAsciiString(TheKey_playerName);
		if (player.isEmpty())
			player = "(neutral)";
		for (ScriptGroup *group = list->getScriptGroup(); group; group = group->getNext())
		{
			AsciiString location(player);
			location.concat(" / ");
			location.concat(group->getName());
			addScripts(group->getScript(), i, location, places);
		}
		addScripts(list->getScript(), i, player, places);
	}
}

// The names of the permanent map reveals made for CoopPlayer1 or <Local Player>, to find the actions that undo them.
static void getReveals(SidesList& sides, NameVec& reveals)
{
	ScriptPlaceVec places;
	getAllScripts(sides, places);
	for (size_t n = 0; n < places.size(); n++)
	{
		for (Int k = 0; k < 2; k++)
		{
			ScriptAction *action = k == 0 ? places[n].m_script->getAction() : places[n].m_script->getFalseAction();
			for (; action; action = action->getNext())
			{
				if (action->getActionType() == ScriptAction::MAP_REVEAL_PERMANENTLY_AT_WAYPOINT &&
						(refersTo(action, 1) > 0 || refersToLocalPlayer(action)))
					reveals.push_back(action->getParameter(3)->getString());
			}
		}
	}
}

// "If nobody plays CoopPlayerN, then CoopPlayer1 gets everything". Runs once.
static Script *makeEmptySlotScript(Int coopIndex)
{
	Condition *isEmpty = newInstance(Condition)(Condition::START_POSITION_IS);
	isEmpty->getParameter(0)->friend_setString(CoopScripts::playerName(coopIndex));
	isEmpty->getParameter(1)->friend_setInt(0);
	OrCondition *group = newInstance(OrCondition);
	group->setFirstAndCondition(isEmpty);

	// The transfer includes the money, but every player only starts with the own amount.
	ScriptAction *noMoney = newInstance(ScriptAction)(ScriptAction::PLAYER_SET_MONEY);
	noMoney->getParameter(0)->friend_setString(CoopScripts::playerName(coopIndex));
	noMoney->getParameter(1)->friend_setInt(0);
	ScriptAction *transfer = newInstance(ScriptAction)(ScriptAction::PLAYER_TRANSFER_OWNERSHIP_PLAYER);
	transfer->getParameter(0)->friend_setString(CoopScripts::playerName(coopIndex));
	transfer->getParameter(1)->friend_setString(CoopScripts::playerName(1));
	noMoney->setNextAction(transfer);

	AsciiString name;
	name.format("Empty slot: %s to %s", CoopScripts::playerName(coopIndex).str(), CoopScripts::playerName(1).str());
	Script *script = newInstance(Script);
	script->setName(name);
	script->setComment("Start position 0 means that nobody plays this slot. Made by Coop Scripts / Set Up Slots.");
	script->setOrCondition(group);
	script->setAction(noMoney);
	// A transfer on the first frame makes the game show the timers of the special powers of the units.
	// Evaluating every second instead of every frame makes the script run a moment later.
	script->setDelayEvalSeconds(1);
	return script;
}

Int CoopScripts::addEmptySlotScripts(SidesList& sides, Bool apply)
{
	ScriptPlaceVec places;
	getAllScripts(sides, places);
	const Int numPlayers = countPlayers(sides);
	Int added = 0;
	for (Int i = 2; i <= numPlayers; i++)
	{
		Bool exists = false;
		for (size_t n = 0; n < places.size() && !exists; n++)
		{
			for (ScriptAction *action = places[n].m_script->getAction(); action; action = action->getNext())
			{
				if (isHandOver(action) && action->getParameter(0)->getString() == playerName(i))
					exists = true;
			}
		}
		if (exists)
			continue;
		added++;
		if (!apply)
			continue;

		SidesInfo *first = sides.findSideInfo(playerName(1));
		if (first->getScriptList() == NULL)
			first->setScriptList(newInstance(ScriptList));
		ScriptList *list = first->getScriptList();
		ScriptGroup *folder = list->getScriptGroup();
		while (folder && folder->getName() != EMPTY_SLOT_FOLDER)
			folder = folder->getNext();
		if (folder == NULL)
		{
			folder = newInstance(ScriptGroup);
			folder->setName(EMPTY_SLOT_FOLDER);
			list->addGroup(folder, 0);
		}
		folder->addScript(makeEmptySlotScript(i), MAX_COOP_PLAYERS);
	}
	return added;
}

//-------------------------------------------------------------------------------------------------
// Difficulty teams
//-------------------------------------------------------------------------------------------------

static const char *const DIFFICULTY_FOLDER = "Coop Difficulty";

// What is there on every difficulty stays in the default team of the player, so there is no Easy team.
enum { DIFFICULTY_TEAM_NORMAL, DIFFICULTY_TEAM_HARD, DIFFICULTY_TEAM_COUNT };
static const char *const s_difficultyTeamLevels[DIFFICULTY_TEAM_COUNT] = { "Normal", "Hard" };

static AsciiString difficultyTeamName(const AsciiString& player, Int level)
{
	AsciiString name;
	name.format("team%s_%s", player.str(), s_difficultyTeamLevels[level]);
	return name;
}

// Does any script delete the team already? Then the map maker has it, maybe with other difficulties.
static Bool hasDeleteScript(SidesList& sides, const AsciiString& team)
{
	ScriptPlaceVec places;
	getAllScripts(sides, places);
	for (size_t n = 0; n < places.size(); n++)
	{
		for (Int k = 0; k < 2; k++)
		{
			ScriptAction *action = k == 0 ? places[n].m_script->getAction() : places[n].m_script->getFalseAction();
			for (; action; action = action->getNext())
			{
				if (action->getActionType() == ScriptAction::TEAM_DELETE && action->getParameter(0)->getString() == team)
					return true;
			}
		}
	}
	return false;
}

// "Delete the team" at the start, only on the difficulties that don't have it.
static Script *makeDifficultyScript(const AsciiString& team, Int level)
{
	Condition *always = newInstance(Condition)(Condition::CONDITION_TRUE);
	OrCondition *group = newInstance(OrCondition);
	group->setFirstAndCondition(always);

	ScriptAction *remove = newInstance(ScriptAction)(ScriptAction::TEAM_DELETE);
	remove->getParameter(0)->friend_setString(team);

	AsciiString name;
	name.format("Difficulty: remove %s", team.str());
	Script *script = newInstance(Script);
	script->setName(name);
	script->setComment(level == DIFFICULTY_TEAM_NORMAL ?
		"The team is only there on Normal and Hard, so it is removed on Easy. Made by Coop Scripts / Difficulty Teams." :
		"The team is only there on Hard, so it is removed on Easy and Normal. Made by Coop Scripts / Difficulty Teams.");
	script->setOrCondition(group);
	script->setAction(remove);
	script->setEasy(true);
	script->setNormal(level == DIFFICULTY_TEAM_HARD);
	script->setHard(false);
	return script;
}

Int CoopScripts::addDifficultyTeams(SidesList& sides, const AsciiString& player, Bool apply, AsciiString& error)
{
	SidesInfo *side = sides.findSideInfo(player);
	if (side == NULL || player.isEmpty() || coopIndexOfPlayer(player))
	{
		error.format("'%s' can't get difficulty teams. Choose an enemy player, not a coop player or the neutral one.", player.str());
		return -1;
	}

	Int level;
	for (level = 0; level < DIFFICULTY_TEAM_COUNT; level++)
	{
		const AsciiString team = difficultyTeamName(player, level);
		if (sides.findSideInfo(team) != NULL)
		{
			error.format("There already is a player with the name %s. Rename it first.", team.str());
			return -1;
		}
		TeamsInfo *existing = sides.findTeamInfo(team);
		if (existing && existing->getDict()->getAsciiString(TheKey_teamOwner) != player)
		{
			error.format("The team %s already exists, but belongs to %s. Rename that team first.", team.str(),
				existing->getDict()->getAsciiString(TheKey_teamOwner).str());
			return -1;
		}
	}

	Int added = 0;
	for (level = 0; level < DIFFICULTY_TEAM_COUNT; level++)
	{
		const AsciiString team = difficultyTeamName(player, level);
		if (sides.findTeamInfo(team) == NULL)
		{
			added++;
			if (apply)
			{
				Dict d;
				d.setAsciiString(TheKey_teamName, team);
				d.setAsciiString(TheKey_teamOwner, player);
				d.setBool(TheKey_teamIsSingleton, false);
				sides.addTeam(&d);
			}
		}

		if (hasDeleteScript(sides, team))
			continue;
		added++;
		if (!apply)
			continue;

		if (side->getScriptList() == NULL)
			side->setScriptList(newInstance(ScriptList));
		ScriptList *list = side->getScriptList();
		ScriptGroup *folder = list->getScriptGroup();
		while (folder && folder->getName() != DIFFICULTY_FOLDER)
			folder = folder->getNext();
		if (folder == NULL)
		{
			folder = newInstance(ScriptGroup);
			folder->setName(DIFFICULTY_FOLDER);
			list->addGroup(folder, 0);
		}
		folder->addScript(makeDifficultyScript(team, level), DIFFICULTY_TEAM_COUNT);
	}
	return added;
}

static void addLine(AsciiString& text, const AsciiString& line)
{
	text.concat("   ");
	text.concat(line);
	text.concat("\r\n");
}

static void addReason(AsciiString& text, const AsciiString& reason, const AsciiString& line)
{
	text.concat("- ");
	text.concat(reason);
	text.concat(":\r\n");
	addLine(text, line);
}

static void addGift(SidesList& sides, ScriptAction *action, const CoopFinding& base, CoopFindingVec& gifts)
{
	Int receiver = 0;
	const Int index = getReceiverParameter(sides, action, &receiver);
	const AsciiString name = getGiftName(action, index);
	size_t n = 0;
	while (n < gifts.size() && !(gifts[n].m_subject == name && gifts[n].m_receiver == receiver))
		n++;
	if (n == gifts.size())
	{
		CoopFinding finding(base);
		finding.m_kind = CoopFinding::FREE_STUFF;
		finding.m_details = "";
		finding.m_subject = name;
		finding.m_receiver = receiver;
		gifts.push_back(finding);
	}
	addLine(gifts[n].m_details, action->getUiText());
	if (action->getActionType() == ScriptAction::CREATE_REINFORCEMENT_TEAM && coopOwnerOfTeam(sides, name))
		gifts[n].m_canCopyTeam = true;
}

// A reinforcement team is finished once every coop player has an own copy of it.
static Bool hasTeamForEach(SidesList& sides, const CoopFinding& gift, Int numPlayers)
{
	if (!gift.m_canCopyTeam || numPlayers < 2)
		return false;
	if (isNameForPlayer(gift.m_subject))
		return true;
	for (Int i = 1; i <= numPlayers; i++)
	{
		if (i != gift.m_receiver && sides.findTeamInfo(nameForPlayer(gift.m_subject, i)) == NULL)
			return false;
	}
	return true;
}

static void findInScript(SidesList& sides, const ScriptPlace& place, const NameVec& reveals, Int numPlayers, CoopFindingVec& findings)
{
	const Bool ownedByCoop = coopIndexOfPlayer(sides.getSideInfo(place.m_side)->getDict()->getAsciiString(TheKey_playerName)) != 0;
	Script *script = place.m_script;
	AsciiString reason;

	CoopFinding conditions;
	conditions.m_kind = CoopFinding::CONDITIONS;
	conditions.m_script = script;
	conditions.m_location = place.m_location;
	CoopFinding copies(conditions);
	copies.m_kind = CoopFinding::COPY_ACTIONS;
	CoopFinding check(conditions);
	check.m_kind = CoopFinding::CHECK_SELF;
	const CoopFinding base(conditions);
	CoopFindingVec gifts;

	for (OrCondition *group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		Condition *unclear = findUnclearCondition(group);
		if (unclear)
			addReason(check.m_details, "Not clear how to extend this condition", unclear->getUiText());
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
		{
			if (refersTo(cond, 1) > 0)
			{
				if (unclear)
					continue;
				AsciiString line(getConditionRule(cond) == ALL_PLAYERS ? "[all players] " : "[any player] ");
				line.concat(cond->getUiText());
				addLine(conditions.m_details, line);
			}
			else if (isIndirectReference(sides, cond, ownedByCoop, reason))
				addReason(check.m_details, reason, cond->getUiText());
		}
	}

	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *action = k == 0 ? script->getAction() : script->getFalseAction();
		for (; action; action = action->getNext())
		{
			switch (getActionRule(sides, action, reveals, ownedByCoop, reason))
			{
				case COPY_IT:
					addLine(copies.m_details, action->getUiText());
					break;
				case CHECK_IT:
					addReason(check.m_details, reason, action->getUiText());
					break;
				case GIVES_STUFF:
					addGift(sides, action, base, gifts);
					break;
				default:
					break;
			}
		}
	}

	if (!conditions.m_details.isEmpty())
	{
		conditions.m_done = extendConditions(script, numPlayers, false) == 0;
		findings.push_back(conditions);
	}
	if (!copies.m_details.isEmpty())
	{
		copies.m_done = extendActions(sides, script->getAction(), reveals, numPlayers, false) == 0 &&
			extendActions(sides, script->getFalseAction(), reveals, numPlayers, false) == 0;
		findings.push_back(copies);
	}
	for (size_t n = 0; n < gifts.size(); n++)
	{
		gifts[n].m_done = hasTeamForEach(sides, gifts[n], numPlayers);
		findings.push_back(gifts[n]);
	}
	if (!check.m_details.isEmpty())
		findings.push_back(check);
}

//-------------------------------------------------------------------------------------------------
// Separate scripts for each player
//-------------------------------------------------------------------------------------------------

static void combinePlayer(Int& result, Int player)
{
	if (player == 0 || player == result)
		return;
	result = result == 0 ? player : -1;
}

static Int coopIndexOfSide(const AsciiString& name, Int scriptOwner)
{
	return name == THIS_PLAYER ? scriptOwner : coopIndexOfPlayer(name);
}

template <class T> void findPlayers(SidesList& sides, T *item, Int scriptOwner, Int& named, Int& teamOwner)
{
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm == NULL)
			continue;
		if (parm->getParameterType() == Parameter::SIDE)
			combinePlayer(named, coopIndexOfSide(parm->getString(), scriptOwner));
		else if (parm->getParameterType() == Parameter::TEAM)
		{
			combinePlayer(named, coopIndexOfDefaultTeam(parm->getString()));
			combinePlayer(teamOwner, coopOwnerOfTeam(sides, parm->getString()));
		}
	}
}

// The only coop player that a script is about, 0 if there is none or more than one.
static Int findOnlyPlayer(SidesList& sides, Script *script, Int scriptOwner)
{
	Int named = 0;
	Int teamOwner = 0;
	for (OrCondition *group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
			findPlayers(sides, cond, scriptOwner, named, teamOwner);
	}
	for (Int k = 0; k < 2; k++)
	{
		for (ScriptAction *action = k == 0 ? script->getAction() : script->getFalseAction(); action; action = action->getNext())
			findPlayers(sides, action, scriptOwner, named, teamOwner);
	}
	if (named != 0)
		return named > 0 ? named : 0;
	return teamOwner > 0 ? teamOwner : 0;
}

// A script and the player it is about.
struct PlayerScript
{
	Script *m_script;
	Int m_owner;	///< coop player that has the script in its list, or 0
	Int m_player;	///< see findOnlyPlayer()
};

// Is it the same name, apart from the number of the player? Like "Ferry P1" and "Ferry P2".
static Bool sameNameForPlayer(const AsciiString& a, Int playerA, const AsciiString& b, Int playerB)
{
	if (a == b || b == nameForPlayer(a, playerB) || a == nameForPlayer(b, playerA))
		return true;
	if (a.getLength() != b.getLength())
		return false;
	const char *textA = a.str();
	const char *textB = b.str();
	for (; *textA; textA++, textB++)
	{
		if (*textA != *textB && !(*textA == '0' + playerA && *textB == '0' + playerB))
			return false;
	}
	return true;
}

static Bool sameParameterForPlayer(SidesList& sides, Parameter *a, const PlayerScript& scriptA, Parameter *b, const PlayerScript& scriptB)
{
	if (a->getParameterType() != b->getParameterType())
		return false;

	Int indexA = 0;
	Int indexB = 0;
	switch (a->getParameterType())
	{
		case Parameter::SIDE:
			indexA = coopIndexOfSide(a->getString(), scriptA.m_owner);
			indexB = coopIndexOfSide(b->getString(), scriptB.m_owner);
			if (indexA || indexB)
				return indexA == scriptA.m_player && indexB == scriptB.m_player;
			return sameParameter(a, b);

		case Parameter::TEAM:
			indexA = coopIndexOfDefaultTeam(a->getString());
			indexB = coopIndexOfDefaultTeam(b->getString());
			if (indexA || indexB)
				return indexA == scriptA.m_player && indexB == scriptB.m_player;
			if (a->getString() == b->getString())
				return true;
			if (coopOwnerOfTeam(sides, a->getString()) == scriptA.m_player && coopOwnerOfTeam(sides, b->getString()) != scriptB.m_player)
				return false;
			return sameNameForPlayer(a->getString(), scriptA.m_player, b->getString(), scriptB.m_player);

		case Parameter::COLOR:
			return true;	// every player can have an own color

		case Parameter::COORD3D:
			return sameParameter(a, b);

		default:
			return a->getInt() == b->getInt() && a->getReal() == b->getReal() &&
				sameNameForPlayer(a->getString(), scriptA.m_player, b->getString(), scriptB.m_player);
	}
}

template <class T> Bool sameParametersForPlayer(SidesList& sides, T *a, const PlayerScript& scriptA, T *b, const PlayerScript& scriptB)
{
	if (a->getNumParameters() != b->getNumParameters())
		return false;
	for (Int i = 0; i < a->getNumParameters(); i++)
	{
		Parameter *parmA = a->getParameter(i);
		Parameter *parmB = b->getParameter(i);
		if (parmA == NULL || parmB == NULL)
		{
			if (parmA != parmB)
				return false;
		}
		else if (!sameParameterForPlayer(sides, parmA, scriptA, parmB, scriptB))
			return false;
	}
	return true;
}

// Does the second script do for its player exactly what the first script does for its player?
static Bool isCounterpart(SidesList& sides, const PlayerScript& a, const PlayerScript& b)
{
	if (a.m_script->isActive() != b.m_script->isActive() || a.m_script->isOneShot() != b.m_script->isOneShot() ||
			a.m_script->isSubroutine() != b.m_script->isSubroutine() || a.m_script->isEasy() != b.m_script->isEasy() ||
			a.m_script->isNormal() != b.m_script->isNormal() || a.m_script->isHard() != b.m_script->isHard())
		return false;

	OrCondition *groupA = a.m_script->getOrCondition();
	OrCondition *groupB = b.m_script->getOrCondition();
	for (; groupA && groupB; groupA = groupA->getNextOrCondition(), groupB = groupB->getNextOrCondition())
	{
		Condition *condA = groupA->getFirstAndCondition();
		Condition *condB = groupB->getFirstAndCondition();
		for (; condA && condB; condA = condA->getNext(), condB = condB->getNext())
		{
			if (condA->getConditionType() != condB->getConditionType() || !sameParametersForPlayer(sides, condA, a, condB, b))
				return false;
		}
		if (condA || condB)
			return false;
	}
	if (groupA || groupB)
		return false;

	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *actionA = k == 0 ? a.m_script->getAction() : a.m_script->getFalseAction();
		ScriptAction *actionB = k == 0 ? b.m_script->getAction() : b.m_script->getFalseAction();
		for (; actionA && actionB; actionA = actionA->getNext(), actionB = actionB->getNext())
		{
			if (actionA->getActionType() != actionB->getActionType() || !sameParametersForPlayer(sides, actionA, a, actionB, b))
				return false;
		}
		if (actionA || actionB)
			return false;
	}
	return true;
}

static void getPlayerScripts(SidesList& sides, const ScriptPlaceVec& places, std::vector<PlayerScript>& scripts)
{
	for (size_t n = 0; n < places.size(); n++)
	{
		PlayerScript script;
		script.m_script = places[n].m_script;
		script.m_owner = coopIndexOfPlayer(sides.getSideInfo(places[n].m_side)->getDict()->getAsciiString(TheKey_playerName));
		script.m_player = findOnlyPlayer(sides, script.m_script, script.m_owner);
		scripts.push_back(script);
	}
}

// Returns true if other coop players have an own version of this script. There is nothing to extend then,
// but a player could have been forgotten. Only adds a finding for the script of the first of the players.
static Bool findOwnScripts(SidesList& sides, const ScriptPlaceVec& places, const std::vector<PlayerScript>& scripts,
	size_t index, Int numPlayers, CoopFindingVec& findings)
{
	const PlayerScript& script = scripts[index];
	if (script.m_player == 0 || script.m_player > numPlayers)
		return false;

	Int i;
	Int found[CoopScripts::MAX_COOP_PLAYERS + 1];
	for (i = 0; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
		found[i] = -1;
	found[script.m_player] = index;
	Bool hasOthers = false;
	for (size_t n = 0; n < scripts.size(); n++)
	{
		const Int player = scripts[n].m_player;
		if (player == 0 || player > numPlayers || found[player] >= 0 || !isCounterpart(sides, script, scripts[n]))
			continue;
		found[player] = n;
		hasOthers = true;
	}
	if (!hasOthers)
		return false;

	for (i = 1; i < script.m_player; i++)
	{
		if (found[i] >= 0)
			return true;
	}

	CoopFinding finding;
	finding.m_kind = CoopFinding::OWN_SCRIPTS;
	finding.m_script = script.m_script;
	finding.m_location = places[index].m_location;
	for (i = 1; i <= numPlayers; i++)
	{
		AsciiString line(CoopScripts::playerName(i));
		line.concat(": ");
		if (found[i] >= 0)
		{
			line.concat(places[found[i]].m_location);
			line.concat(" / ");
			line.concat(places[found[i]].m_script->getName());
		}
		else
		{
			line.concat("MISSING");
			AsciiString number;
			number.format(finding.m_subject.isEmpty() ? "P%d" : ", P%d", i);
			finding.m_subject.concat(number);
		}
		addLine(finding.m_details, line);
	}
	finding.m_done = finding.m_subject.isEmpty();
	findings.push_back(finding);
	return true;
}

//-------------------------------------------------------------------------------------------------
// <Local Player>
//-------------------------------------------------------------------------------------------------

// It is the player that sits at the PC, so every PC would do something else. In the mission it always was
// the player that is CoopPlayer1 now, so it is replaced by CoopPlayer1 and then treated like any other
// condition or action for CoopPlayer1.

template <class T> void replaceLocalPlayer(T *item, Int coopIndex)
{
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm && parm->getParameterType() == Parameter::SIDE && parm->getString() == LOCAL_PLAYER)
			parm->friend_setString(CoopScripts::playerName(coopIndex));
	}
}

// With player 0 all coop players are included, otherwise the script is only about the given one.
static void fixLocalPlayer(SidesList& sides, Script *script, const NameVec& reveals, Int numPlayers, Int player)
{
	for (OrCondition *group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		Bool found = false;
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
		{
			if (!refersToLocalPlayer(cond))
				continue;
			replaceLocalPlayer(cond, player ? player : 1);
			found = true;
		}
		if (found && player == 0 && findUnclearCondition(group) == NULL)
		{
			extendAllPlayers(group, numPlayers, true);
			extendAnyPlayer(script, group, numPlayers, true);
		}
	}

	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *list = k == 0 ? script->getAction() : script->getFalseAction();
		for (ScriptAction *action = list; action; action = action->getNext())
		{
			if (!refersToLocalPlayer(action))
				continue;
			replaceLocalPlayer(action, player ? player : 1);
			if (player == 0)
				extendAction(sides, list, action, reveals, numPlayers, true);
		}
	}
}

// What fixLocalPlayer() does with an action.
static AsciiString describeLocalPlayerFix(SidesList& sides, ScriptAction *action, const NameVec& reveals, Int player)
{
	AsciiString result;
	if (player)
	{
		result.format("[%s] ", CoopScripts::playerName(player).str());
		return result;
	}
	AsciiString reason;
	ScriptAction *copy = copyAction(action);
	replaceLocalPlayer(copy, 1);
	switch (getActionRule(sides, copy, reveals, false, reason))
	{
		case COPY_IT:			result = "[each player] "; break;
		case GIVES_STUFF:	result = "[CoopPlayer1, then choose who gets it] "; break;
		default:					result = "[CoopPlayer1, then check it yourself] "; break;
	}
	copy->deleteInstance();
	return result;
}

static void findLocalPlayer(SidesList& sides, const ScriptPlace& place, const NameVec& reveals, Int player, CoopFindingVec& findings)
{
	CoopFinding finding;
	finding.m_kind = CoopFinding::LOCAL_PLAYERS;
	finding.m_script = place.m_script;
	finding.m_location = place.m_location;
	finding.m_receiver = player;

	for (OrCondition *group = place.m_script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
		{
			if (!refersToLocalPlayer(cond))
				continue;
			AsciiString line;
			if (player)
				line.format("[%s] ", CoopScripts::playerName(player).str());
			else if (getConditionRule(cond) == UNCLEAR)
				line = "[CoopPlayer1, then check it yourself] ";
			else
				line = getConditionRule(cond) == ALL_PLAYERS ? "[all players] " : "[any player] ";
			line.concat(cond->getUiText());
			addLine(finding.m_details, line);
		}
	}
	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *action = k == 0 ? place.m_script->getAction() : place.m_script->getFalseAction();
		for (; action; action = action->getNext())
		{
			if (!refersToLocalPlayer(action))
				continue;
			AsciiString line = describeLocalPlayerFix(sides, action, reveals, player);
			line.concat(action->getUiText());
			addLine(finding.m_details, line);
		}
	}
	if (!finding.m_details.isEmpty())
		findings.push_back(finding);
}

//-------------------------------------------------------------------------------------------------
// Checked by hand
//-------------------------------------------------------------------------------------------------

// The line in the comment of the script. It has the number of coop players the map had, because adding a
// player makes it necessary to check again. Free stuff and missing scripts don't depend on that.
static AsciiString makeCheckedLine(const CoopFinding& finding, Int numPlayers)
{
	static const char *const names[] = { "conditions", "copies", "free stuff", "check yourself", "no script for", "local player" };
	AsciiString line("[Coop checked");
	if (finding.m_kind != CoopFinding::FREE_STUFF && finding.m_kind != CoopFinding::OWN_SCRIPTS)
	{
		AsciiString count;
		count.format(" for %d players", numPlayers);
		line.concat(count);
	}
	line.concat(": ");
	line.concat(names[finding.m_kind]);
	if (!finding.m_subject.isEmpty())
	{
		line.concat(" ");
		line.concat(finding.m_subject);
	}
	line.concat("]");
	return line;
}

static Bool hasCheckedLine(const CoopFinding& finding, Int numPlayers)
{
	const AsciiString comment = finding.m_script->getComment();
	for (Int i = numPlayers; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		if (strstr(comment.str(), makeCheckedLine(finding, i).str()) != NULL)
			return true;
	}
	return false;
}

void CoopScripts::setChecked(SidesList& sides, const CoopFinding& finding, Bool checked)
{
	CString comment(finding.m_script->getComment().str());
	for (Int i = 1; i <= MAX_COOP_PLAYERS; i++)
	{
		const CString line(makeCheckedLine(finding, i).str());
		comment.Replace("\r\n" + line, "");
		comment.Replace(line, "");
	}
	if (checked)
	{
		if (!comment.IsEmpty())
			comment += "\r\n";
		comment += makeCheckedLine(finding, countPlayers(sides)).str();
	}
	finding.m_script->setComment(AsciiString((LPCTSTR)comment));
	finding.m_script->setDirty(true);
}

void CoopScripts::findScripts(SidesList& sides, CoopFindingVec& findings)
{
	findings.clear();
	const Int numPlayers = countPlayers(sides);
	if (numPlayers == 0)
		return;

	NameVec reveals;
	getReveals(sides, reveals);
	ScriptPlaceVec places;
	getAllScripts(sides, places);
	std::vector<PlayerScript> scripts;
	getPlayerScripts(sides, places, scripts);
	size_t n;
	for (n = 0; n < places.size(); n++)
	{
		const Bool hasOwnScripts = findOwnScripts(sides, places, scripts, n, numPlayers, findings);
		// A script that is only about one of the other players, or has versions for them, stays with its player.
		const Bool isForOne = hasOwnScripts || (scripts[n].m_player > 1 && scripts[n].m_player <= numPlayers);
		findLocalPlayer(sides, places[n], reveals, isForOne ? scripts[n].m_player : 0, findings);
		if (!hasOwnScripts)
			findInScript(sides, places[n], reveals, numPlayers, findings);
	}
	for (n = 0; n < findings.size(); n++)
		findings[n].m_checked = hasCheckedLine(findings[n], numPlayers);
}

void CoopScripts::wingIt(SidesList& sides, const CoopFinding& finding)
{
	const Int numPlayers = countPlayers(sides);
	if (finding.m_kind == CoopFinding::CONDITIONS)
		extendConditions(finding.m_script, numPlayers, true);
	else if (finding.m_kind == CoopFinding::COPY_ACTIONS)
	{
		NameVec reveals;
		getReveals(sides, reveals);
		extendActions(sides, finding.m_script->getAction(), reveals, numPlayers, true);
		extendActions(sides, finding.m_script->getFalseAction(), reveals, numPlayers, true);
	}
	else if (finding.m_kind == CoopFinding::LOCAL_PLAYERS)
	{
		NameVec reveals;
		getReveals(sides, reveals);
		fixLocalPlayer(sides, finding.m_script, reveals, numPlayers, finding.m_receiver);
	}
	finding.m_script->setDirty(true);
}

void CoopScripts::giveTo(SidesList& sides, const CoopFinding& finding, Int coopIndex)
{
	finding.m_script->setDirty(true);
	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *action = k == 0 ? finding.m_script->getAction() : finding.m_script->getFalseAction();
		for (; action; action = action->getNext())
		{
			Int receiver = 0;
			const Int index = getReceiverParameter(sides, action, &receiver);
			if (index < 0 || receiver != finding.m_receiver || !(getGiftName(action, index) == finding.m_subject))
				continue;

			Parameter *parm = action->getParameter(index);
			if (parm->getParameterType() == Parameter::SIDE)
				parm->friend_setString(playerName(coopIndex));
			else if (coopIndexOfDefaultTeam(parm->getString()))
				parm->friend_setString(defaultTeam(coopIndex));
			else
			{
				// the units belong to whoever owns their team.
				sides.findTeamInfo(parm->getString())->getDict()->setAsciiString(TheKey_teamOwner, playerName(coopIndex));
			}
		}
	}
}

// Replaces a team in the parameters of an action. Returns false if it doesn't use that team.
static Bool replaceTeam(ScriptAction *action, const AsciiString& from, const AsciiString& to)
{
	Bool found = false;
	for (Int i = 0; i < action->getNumParameters(); i++)
	{
		Parameter *parm = action->getParameter(i);
		if (parm && parm->getParameterType() == Parameter::TEAM && parm->getString() == from)
		{
			parm->friend_setString(to);
			found = true;
		}
	}
	return found;
}

void CoopScripts::copyTeamForEach(SidesList& sides, const CoopFinding& finding)
{
	const Int numPlayers = countPlayers(sides);
	const AsciiString teamName = finding.m_subject;
	if (!finding.m_canCopyTeam || sides.findTeamInfo(teamName) == NULL)
		return;

	Int i;
	const Dict teamDict = *sides.findTeamInfo(teamName)->getDict();
	for (i = 1; i <= numPlayers; i++)
	{
		const AsciiString newName = nameForPlayer(teamName, i);
		if (i == finding.m_receiver || sides.findTeamInfo(newName) != NULL)
			continue;
		Dict d = teamDict;
		d.setAsciiString(TheKey_teamName, newName);
		d.setAsciiString(TheKey_teamOwner, playerName(i));
		sides.addTeam(&d);
	}

	// the new teams need the orders of the original one too.
	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *list = k == 0 ? finding.m_script->getAction() : finding.m_script->getFalseAction();
		for (ScriptAction *action = list; action; action = action->getNext())
		{
			// unit names are unique, so those can't be created twice.
			if (action->getActionType() == ScriptAction::CREATE_NAMED_ON_TEAM_AT_WAYPOINT ||
					action->getActionType() == ScriptAction::UNIT_SPAWN_NAMED_LOCATION_ORIENTATION)
				continue;
			ScriptAction *after = action;
			for (i = 1; i <= numPlayers; i++)
			{
				if (i == finding.m_receiver)
					continue;
				ScriptAction *copy = copyAction(action);
				if (replaceTeam(copy, teamName, nameForPlayer(teamName, i)))
					insertAction(list, &after, copy, true);
				else
					copy->deleteInstance();
			}
		}
	}
	finding.m_script->setDirty(true);
}

//-------------------------------------------------------------------------------------------------
// Removing players
//-------------------------------------------------------------------------------------------------

// Is this the copy of a team for a player that is removed? The team itself may be gone already.
static Bool isTeamCopyOf(SidesList& sides, const AsciiString& teamName, Int coopIndex)
{
	if (!isNameForPlayer(teamName, coopIndex))
		return false;
	TeamsInfo *team = sides.findTeamInfo(teamName);
	return team == NULL || team->getDict()->getAsciiString(TheKey_teamOwner) == CoopScripts::playerName(coopIndex);
}

template <class T> Bool mentionsPlayer(SidesList& sides, T *item, Int coopIndex)
{
	if (refersTo(item, coopIndex) > 0)
		return true;
	for (Int i = 0; i < item->getNumParameters(); i++)
	{
		Parameter *parm = item->getParameter(i);
		if (parm && parm->getParameterType() == Parameter::TEAM && isTeamCopyOf(sides, parm->getString(), coopIndex))
			return true;
	}
	return false;
}

static Bool scriptMentionsPlayer(SidesList& sides, Script *script, Int coopIndex)
{
	for (OrCondition *group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
		{
			if (mentionsPlayer(sides, cond, coopIndex))
				return true;
		}
	}
	for (Int k = 0; k < 2; k++)
	{
		ScriptAction *action = k == 0 ? script->getAction() : script->getFalseAction();
		for (; action; action = action->getNext())
		{
			if (mentionsPlayer(sides, action, coopIndex))
				return true;
		}
	}
	return false;
}

static Bool sameAction(ScriptAction *a, ScriptAction *b)
{
	return a->getActionType() == b->getActionType() && sameParameters(a, b);
}

// Does the list have the action that this one repeats for the player? See extendAction() and copyTeamForEach().
static Bool isActionCopy(SidesList& sides, ScriptAction *list, ScriptAction *action, Int coopIndex)
{
	for (ScriptAction *original = list; original; original = original->getNext())
	{
		if (original == action || original->getActionType() != action->getActionType())
			continue;

		ScriptAction *copy = makeActionForPlayer(original, coopIndex);
		Bool found = !sameAction(copy, original) && sameAction(copy, action);
		copy->deleteInstance();

		for (Int i = 0; i < original->getNumParameters() && !found; i++)
		{
			Parameter *parm = original->getParameter(i);
			if (parm == NULL || parm->getParameterType() != Parameter::TEAM)
				continue;
			const AsciiString teamName = parm->getString();
			const AsciiString copyName = nameForPlayer(teamName, coopIndex);
			if (!isTeamCopyOf(sides, copyName, coopIndex))
				continue;
			copy = copyAction(original);
			replaceTeam(copy, teamName, copyName);
			found = sameAction(copy, action);
			copy->deleteInstance();
		}
		if (found)
			return true;
	}
	return false;
}

static Int removeActionCopies(SidesList& sides, Script *script, Bool falseActions, Int coopIndex)
{
	// Compare all of them before deleting any, a copy can be the original of another copy.
	ScriptAction *list = falseActions ? script->getFalseAction() : script->getAction();
	std::vector<ScriptAction*> copies;
	for (ScriptAction *action = list; action; action = action->getNext())
	{
		if (isActionCopy(sides, list, action, coopIndex))
			copies.push_back(action);
	}
	for (size_t n = 0; n < copies.size(); n++)
	{
		if (falseActions)
			script->deleteFalseAction(copies[n]);
		else
			script->deleteAction(copies[n]);
	}
	return copies.size();
}

// The reverse of extendConditions(). The groups come first, because they repeat the "all players" conditions too.
static Int removeConditionCopies(Script *script, Int coopIndex)
{
	std::vector<OrCondition*> groups;
	OrCondition *group;
	for (group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		Bool found = false;
		for (OrCondition *original = script->getOrCondition(); original && !found; original = original->getNextOrCondition())
		{
			if (original == group)
				continue;
			OrCondition *copy = makeGroupForPlayer(original, coopIndex);
			found = !sameGroup(copy, original) && sameGroup(copy, group);
			copy->deleteInstance();
		}
		if (found)
			groups.push_back(group);
	}
	for (size_t g = 0; g < groups.size(); g++)
		script->deleteOrCondition(groups[g]);

	Int removed = groups.size();
	for (group = script->getOrCondition(); group; group = group->getNextOrCondition())
	{
		std::vector<Condition*> conditions;
		for (Condition *cond = group->getFirstAndCondition(); cond; cond = cond->getNext())
		{
			if (getConditionRule(cond) != ALL_PLAYERS || refersTo(cond, coopIndex) == 0)
				continue;
			Bool found = false;
			for (Condition *original = group->getFirstAndCondition(); original && !found; original = original->getNext())
			{
				if (original == cond || refersTo(original, 1) == 0)
					continue;
				Condition *copy = copyCondition(original);
				replaceFirstPlayer(copy, coopIndex);
				found = sameCondition(copy, cond);
				copy->deleteInstance();
			}
			if (found)
				conditions.push_back(cond);
		}
		for (size_t c = 0; c < conditions.size(); c++)
			group->deleteCondition(conditions[c]);
		removed += conditions.size();
	}
	return removed;
}

// Is this still what makeEmptySlotScript() made? If the map maker added something, the script is kept.
static Bool isEmptySlotScript(Script *script, Int coopIndex)
{
	OrCondition *group = script->getOrCondition();
	if (group == NULL || group->getNextOrCondition() != NULL || script->getFalseAction() != NULL)
		return false;

	Script *made = makeEmptySlotScript(coopIndex);
	Bool same = sameGroup(group, made->getOrCondition());
	ScriptAction *a = script->getAction();
	ScriptAction *b = made->getAction();
	while (same && a && b)
	{
		same = sameAction(a, b);
		a = a->getNext();
		b = b->getNext();
	}
	same = same && a == NULL && b == NULL;
	made->deleteInstance();
	return same;
}

static Int removeEmptySlotScripts(SidesList& sides, Int coopIndex)
{
	Int removed = 0;
	for (Int s = 0; s < sides.getNumSides(); s++)
	{
		ScriptList *list = sides.getSideInfo(s)->getScriptList();
		if (list == NULL)
			continue;
		Script *script;
		Script *nextScript;
		for (script = list->getScript(); script; script = nextScript)
		{
			nextScript = script->getNext();
			if (isEmptySlotScript(script, coopIndex))
			{
				list->deleteScript(script);
				removed++;
			}
		}
		ScriptGroup *nextFolder;
		for (ScriptGroup *folder = list->getScriptGroup(); folder; folder = nextFolder)
		{
			nextFolder = folder->getNext();
			Bool changed = false;
			for (script = folder->getScript(); script; script = nextScript)
			{
				nextScript = script->getNext();
				if (isEmptySlotScript(script, coopIndex))
				{
					folder->deleteScript(script);
					changed = true;
					removed++;
				}
			}
			if (changed && folder->getScript() == NULL && folder->getName() == EMPTY_SLOT_FOLDER)
				list->deleteGroup(folder);
		}
	}
	return removed;
}

static Int countObjectsOfTeam(const AsciiString& teamName)
{
	Int count = 0;
	for (MapObject *object = MapObject::getFirstMapObject(); object; object = object->getNext())
	{
		Bool exists = false;
		if (object->getProperties()->getAsciiString(TheKey_originalOwner, &exists) == teamName && exists)
			count++;
	}
	return count;
}

void CoopScripts::removePlayers(SidesList& sides, Int count, CoopRemoval& removal)
{
	removal = CoopRemoval();
	if (count < 1 || sides.findSideInfo(playerName(1)) == NULL)
		return;

	Int i;
	ScriptPlaceVec places;
	getAllScripts(sides, places);
	for (i = count + 1; i <= MAX_COOP_PLAYERS; i++)
	{
		Int side = -1;
		if (sides.findSideInfo(playerName(i), &side) == NULL || side < 0)
			continue;
		for (size_t p = 0; p < places.size(); p++)
		{
			if (places[p].m_side == side)
				removal.m_ownScripts++;
		}
	}

	for (i = count + 1; i <= MAX_COOP_PLAYERS; i++)
	{
		Int side = -1;
		if (sides.findSideInfo(playerName(i), &side) == NULL || side < 0)
			continue;

		// The default team and the copies made for this player go. A team of the mission that was given to this
		// player goes back to CoopPlayer1, like the units of an empty slot.
		for (Int t = sides.getNumTeams() - 1; t >= 0; t--)
		{
			Dict *team = sides.getTeamInfo(t)->getDict();
			if (!(team->getAsciiString(TheKey_teamOwner) == playerName(i)))
				continue;
			const AsciiString teamName = team->getAsciiString(TheKey_teamName);
			if (teamName == defaultTeam(i) || isNameForPlayer(teamName, i))
			{
				removal.m_objects += countObjectsOfTeam(teamName);
				sides.removeTeam(t);
			}
			else
			{
				team->setAsciiString(TheKey_teamOwner, playerName(1));
				removal.m_returnedTeams++;
			}
		}
		sides.removeSide(side);
		removal.m_players++;
	}
	if (removal.m_players > 0)
		sides.validateSides();	// takes the players out of the alliances

	for (i = count + 1; i <= MAX_COOP_PLAYERS; i++)
		removal.m_emptySlotScripts += removeEmptySlotScripts(sides, i);

	places.clear();
	getAllScripts(sides, places);
	for (size_t n = 0; n < places.size(); n++)
	{
		Script *script = places[n].m_script;
		Int conditions = 0;
		Int actions = 0;
		for (i = count + 1; i <= MAX_COOP_PLAYERS; i++)
		{
			conditions += removeConditionCopies(script, i);
			actions += removeActionCopies(sides, script, false, i);
			actions += removeActionCopies(sides, script, true, i);
		}
		if (conditions + actions > 0)
			script->setDirty(true);
		removal.m_conditions += conditions;
		removal.m_actions += actions;

		Bool mentioned = false;
		for (i = count + 1; i <= MAX_COOP_PLAYERS && !mentioned; i++)
			mentioned = scriptMentionsPlayer(sides, script, i);
		if (mentioned)
		{
			AsciiString line(places[n].m_location);
			line.concat(" / ");
			line.concat(script->getName());
			removal.m_leftovers.push_back(line);
		}
	}
}

/////////////////////////////////////////////////////////////////////////////
// CoopBasePlayerDialog dialog

CoopBasePlayerDialog::CoopBasePlayerDialog(SidesList& sides, Bool forEnemy, CWnd* pParent /*=NULL*/) :
	CDialog(CoopBasePlayerDialog::IDD, pParent),
	m_sides(sides),
	m_forEnemy(forEnemy)
{
}

BEGIN_MESSAGE_MAP(CoopBasePlayerDialog, CDialog)
	ON_NOTIFY(NM_DBLCLK, IDC_COOP_PLAYERS, OnDblclkList)
END_MESSAGE_MAP()

BOOL CoopBasePlayerDialog::OnInitDialog()
{
	CDialog::OnInitDialog();

	if (m_forEnemy)
	{
		SetWindowText("Choose the Enemy Player");
		SetDlgItemText(IDC_COOP_PLAYERS_INFO, "Which player gets the difficulty teams? Its objects in team<Player>_Normal are there "
			"on Normal and Hard, in team<Player>_Hard only on Hard, and in its default team on every difficulty.");
	}

	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_PLAYERS);
	list->SendMessage(LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
	CRect rect;
	list->GetClientRect(&rect);
	const Int width = rect.Width() - ::GetSystemMetrics(SM_CXVSCROLL);
	list->InsertColumn(0, "Player", LVCFMT_LEFT, width * 34 / 100);
	list->InsertColumn(1, "Faction", LVCFMT_LEFT, width * 26 / 100);
	list->InsertColumn(2, "Played by", LVCFMT_LEFT, width * 14 / 100);
	list->InsertColumn(3, "Buildings", LVCFMT_LEFT, width * 13 / 100);
	list->InsertColumn(4, "Others", LVCFMT_LEFT, width * 13 / 100);

	Int i;
	std::vector<Int> buildings, others;
	countObjects(m_sides, buildings, others);

	// Select the human player with the most objects, or for an enemy the computer player with the most.
	Int best = -1;
	Int bestScore = -1;
	for (i = 0; i < m_sides.getNumSides(); i++)
	{
		Dict *dict = m_sides.getSideInfo(i)->getDict();
		const AsciiString name = dict->getAsciiString(TheKey_playerName);
		if (name.isEmpty() || coopIndexOfPlayer(name))
			continue;
		const Bool human = dict->getBool(TheKey_playerIsHuman);
		const Int row = list->GetItemCount();
		AsciiString number;
		list->InsertItem(row, name.str());
		list->SetItemText(row, 1, dict->getAsciiString(TheKey_playerFaction).str());
		list->SetItemText(row, 2, human ? "Human" : "Computer");
		number.format("%d", buildings[i]);
		list->SetItemText(row, 3, number.str());
		number.format("%d", others[i]);
		list->SetItemText(row, 4, number.str());

		const Int score = buildings[i] + others[i] + (human != m_forEnemy ? 1000000 : 0);
		if (score > bestScore)
		{
			bestScore = score;
			best = row;
		}
	}
	if (best >= 0)
	{
		list->SetItemState(best, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		list->EnsureVisible(best, FALSE);
	}
	GetDlgItem(IDOK)->EnableWindow(best >= 0);
	return TRUE;
}

void CoopBasePlayerDialog::OnDblclkList(NMHDR* /*pNMHDR*/, LRESULT* pResult)
{
	*pResult = 0;
	OnOK();
}

void CoopBasePlayerDialog::OnOK()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_PLAYERS);
	const Int row = list->GetNextItem(-1, LVNI_SELECTED);
	if (row < 0)
		return;
	m_player = AsciiString((LPCTSTR)list->GetItemText(row, 0));
	CDialog::OnOK();
}

/////////////////////////////////////////////////////////////////////////////
// CoopScriptsDialog dialog

enum { COLUMN_TYPE, COLUMN_STATUS, COLUMN_SCRIPT, COLUMN_LOCATION };

static const UINT UNTICKED_STATE = INDEXTOSTATEIMAGEMASK(1);
static const UINT TICKED_STATE = INDEXTOSTATEIMAGEMASK(2);

static Bool isTicked(CListCtrl *list, Int row)
{
	return list->GetItemState(row, LVIS_STATEIMAGEMASK) == TICKED_STATE;
}

CoopScriptsDialog::CoopScriptsDialog(SidesList& sides, CWnd* pParent /*=NULL*/) :
	CDialog(CoopScriptsDialog::IDD, pParent),
	m_sides(sides),
	m_undo(NULL),
	m_changed(false),
	m_filling(false)
{
}

CoopScriptsDialog::~CoopScriptsDialog()
{
	delete m_undo;
}

BEGIN_MESSAGE_MAP(CoopScriptsDialog, CDialog)
	ON_BN_CLICKED(IDC_COOP_SETUP, OnSetUpSlots)
	ON_BN_CLICKED(IDC_COOP_TICKALL, OnTickAll)
	ON_BN_CLICKED(IDC_COOP_TICKNONE, OnTickNone)
	ON_BN_CLICKED(IDC_COOP_WINGIT, OnWingIt)
	ON_BN_CLICKED(IDC_COOP_UNDO, OnUndoWing)
	ON_BN_CLICKED(IDC_COOP_EDIT, OnEditScript)
	ON_BN_CLICKED(IDC_COOP_GIVE_APPLY, OnGiveApply)
	ON_BN_CLICKED(IDC_COOP_HIDEDONE, OnHideDone)
	ON_BN_CLICKED(IDC_COOP_CHECKED, OnMarkChecked)
	ON_BN_CLICKED(IDC_COOP_CHECKEDLIST, OnCheckedList)
	ON_BN_CLICKED(IDC_COOP_MAPSETTINGS, OnMapSettings)
	ON_BN_CLICKED(IDC_COOP_CAMPAIGN, OnCampaign)
	ON_BN_CLICKED(IDC_COOP_DIFFICULTY, OnDifficultyTeams)
	ON_WM_CTLCOLOR()
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_COOP_LIST, OnItemChanged)
	ON_NOTIFY(LVN_ITEMCHANGING, IDC_COOP_LIST, OnItemChanging)
	ON_NOTIFY(NM_DBLCLK, IDC_COOP_LIST, OnDblclkList)
END_MESSAGE_MAP()

BOOL CoopScriptsDialog::OnInitDialog()
{
	CDialog::OnInitDialog();

	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	list->SendMessage(LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
	CRect rect;
	list->GetClientRect(&rect);
	const Int width = rect.Width() - ::GetSystemMetrics(SM_CXVSCROLL);
	list->InsertColumn(COLUMN_TYPE, "What", LVCFMT_LEFT, width * 22 / 100);
	list->InsertColumn(COLUMN_STATUS, "Status", LVCFMT_LEFT, width * 18 / 100);
	list->InsertColumn(COLUMN_SCRIPT, "Script", LVCFMT_LEFT, width * 32 / 100);
	list->InsertColumn(COLUMN_LOCATION, "Player / Folder", LVCFMT_LEFT, width * 28 / 100);

	CComboBox *combo = (CComboBox*)GetDlgItem(IDC_COOP_COUNT);
	for (Int i = 2; i <= CoopScripts::MAX_COOP_PLAYERS; i++)
	{
		CString text;
		text.Format("%d", i);
		combo->AddString(text);
	}
	const Int numPlayers = CoopScripts::countPlayers(m_sides);
	combo->SetCurSel(numPlayers > 2 ? numPlayers - 2 : 0);

	((CButton*)GetDlgItem(IDC_COOP_HIDEDONE))->SetCheck(::AfxGetApp()->GetProfileInt(SCRIPT_DIALOG_SECTION, "CoopHideDone", 0) ? 1 : 0);

	refresh(false);
	return TRUE;
}

// Scan the scripts again and fill the list.
void CoopScriptsDialog::refresh(Bool keepTicks)
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	Int row;

	// Everything that can be winged is ticked, except what the user has unticked before.
	CoopFindingVec unticked;
	if (keepTicks)
	{
		for (row = 0; row < list->GetItemCount(); row++)
		{
			const CoopFinding& finding = m_findings[list->GetItemData(row)];
			if (finding.canWing() && !isTicked(list, row))
				unticked.push_back(finding);
		}
	}
	const Int oldSelection = list->GetNextItem(-1, LVNI_SELECTED);
	const Int oldTop = list->GetTopIndex();

	CoopScripts::findScripts(m_sides, m_findings);

	m_filling = true;
	list->SetRedraw(FALSE);
	list->DeleteAllItems();
	static const char *const types[] = { "Conditions", "Copy for each player", "Free stuff", "Check yourself", "Own scripts", "Local player" };
	static const Int order[] = { CoopFinding::LOCAL_PLAYERS, CoopFinding::OWN_SCRIPTS, CoopFinding::CONDITIONS, CoopFinding::COPY_ACTIONS,
		CoopFinding::FREE_STUFF, CoopFinding::CHECK_SELF };
	const Bool hideDone = ((CButton*)GetDlgItem(IDC_COOP_HIDEDONE))->GetCheck() == 1;
	const Bool onlyChecked = ((CButton*)GetDlgItem(IDC_COOP_CHECKEDLIST))->GetCheck() == 1;
	Int counts[6] = { 0, 0, 0, 0, 0, 0 };
	Int numChecked = 0;
	row = 0;

	// Grouped by what there is to do.
	for (Int o = 0; o < sizeof(order) / sizeof(order[0]); o++)
	{
		const Int kind = order[o];
		for (size_t n = 0; n < m_findings.size(); n++)
		{
			const CoopFinding& finding = m_findings[n];
			if (finding.m_kind != kind)
				continue;
			const Bool open = !finding.m_done && !finding.m_checked;
			if (open)
				counts[kind]++;
			if (finding.m_checked)
				numChecked++;
			if (onlyChecked ? !finding.m_checked : (hideDone && !open))
				continue;

			AsciiString status("To do");
			if (finding.m_checked)
				status = "Checked";
			else if (finding.m_done)
				status = "Done";
			else if (finding.m_kind == CoopFinding::LOCAL_PLAYERS)
				status = "Can mismatch";
			else if (finding.m_kind == CoopFinding::OWN_SCRIPTS)
				status.format("Missing: %s", finding.m_subject.str());
			else if (finding.m_kind == CoopFinding::FREE_STUFF)
				status.format("%s gets it", CoopScripts::playerName(finding.m_receiver).str());
			else if (finding.m_kind == CoopFinding::CHECK_SELF)
				status = "-";

			Bool tick = finding.canWing();
			for (size_t u = 0; u < unticked.size() && tick; u++)
			{
				if (unticked[u].m_script == finding.m_script && unticked[u].m_kind == finding.m_kind)
					tick = false;
			}

			list->InsertItem(row, types[finding.m_kind]);
			list->SetItemText(row, COLUMN_STATUS, status.str());
			list->SetItemText(row, COLUMN_SCRIPT, finding.m_script->getName().str());
			list->SetItemText(row, COLUMN_LOCATION, finding.m_location.str());
			list->SetItemData(row, n);
			list->SetItemState(row, tick ? TICKED_STATE : UNTICKED_STATE, LVIS_STATEIMAGEMASK);
			row++;
		}
	}
	if (row > 0)
	{
		// scroll to the end first, so that the old top row ends up at the top again.
		const Int select = oldSelection < 0 ? 0 : (oldSelection < row ? oldSelection : row - 1);
		list->EnsureVisible(row - 1, FALSE);
		list->EnsureVisible(oldTop < row ? oldTop : row - 1, FALSE);
		list->SetItemState(select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		list->EnsureVisible(select, FALSE);
	}
	list->SetRedraw(TRUE);
	list->Invalidate();
	m_filling = false;

	// Summary
	const Int numPlayers = CoopScripts::countPlayers(m_sides);
	CString text;
	if (numPlayers == 0)
		text = "The map has no CoopPlayer1 yet. Choose the number of players and press Set Up Slots, which asks for the player of the mission.";
	else if (numPlayers == 1)
		text = "The map only has CoopPlayer1. Choose the number of players and press Set Up Slots first.";
	else
	{
		text.Format("%d coop players. Open: %d local player, %d missing player, %d conditions, %d copies, %d free stuff, %d check yourself. Checked: %d.",
			numPlayers, counts[CoopFinding::LOCAL_PLAYERS], counts[CoopFinding::OWN_SCRIPTS], counts[CoopFinding::CONDITIONS],
			counts[CoopFinding::COPY_ACTIONS], counts[CoopFinding::FREE_STUFF], counts[CoopFinding::CHECK_SELF], numChecked);
		if (CoopScripts::fixAlliances(m_sides, false) > 0)
			text += "\nSome players don't treat every coop player like CoopPlayer1 yet. Set Up Slots fixes that.";
		else if (CoopScripts::addEmptySlotScripts(m_sides, false) > 0)
			text += "\nNobody gets the units of empty slots yet. Set Up Slots adds scripts that give them to CoopPlayer1.";
	}
	SetDlgItemText(IDC_COOP_SUMMARY, text);

	// Shorten "CoopPlayer2, CoopPlayer3" to "CoopPlayer2, 3" to have room for all of them.
	CString noUnits(CoopScripts::findPlayersWithoutUnits(m_sides).str());
	if (!noUnits.IsEmpty())
	{
		noUnits.Replace(", CoopPlayer", ", ");
		noUnits = "WARNING: no buildings or units yet for\n" + noUnits;
	}
	SetDlgItemText(IDC_COOP_NOUNITS, noUnits);

	CComboBox *combo = (CComboBox*)GetDlgItem(IDC_COOP_GIVE);
	const Int oldChoice = combo->GetCurSel();
	combo->ResetContent();
	for (Int i = 1; i <= numPlayers; i++)
		combo->AddString(CoopScripts::playerName(i).str());
	combo->AddString("A copy for each player");
	combo->SetCurSel(oldChoice >= 0 && oldChoice < combo->GetCount() ? oldChoice : 0);

	updateButtons();
}

Int CoopScriptsDialog::getSelected()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	const Int row = list->GetNextItem(-1, LVNI_SELECTED);
	return row < 0 ? -1 : (Int)list->GetItemData(row);
}

void CoopScriptsDialog::updateButtons()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	const Int selected = getSelected();
	const Int numPlayers = CoopScripts::countPlayers(m_sides);

	Bool gift = false;
	for (Int row = list->GetNextItem(-1, LVNI_SELECTED); row >= 0; row = list->GetNextItem(row, LVNI_SELECTED))
	{
		if (m_findings[list->GetItemData(row)].m_kind == CoopFinding::FREE_STUFF)
			gift = true;
	}

	AsciiString text;
	if (selected >= 0)
	{
		const CoopFinding& finding = m_findings[selected];
		switch (finding.m_kind)
		{
			case CoopFinding::CONDITIONS:
				text = "Conditions that test CoopPlayer1. Wing It adds the other coop players.\r\n\r\n";
				break;
			case CoopFinding::COPY_ACTIONS:
				text = "Actions for CoopPlayer1. Wing It repeats them for the other coop players.\r\n\r\n";
				break;
			case CoopFinding::FREE_STUFF:
				text.format("Gives '%s' to %s. Choose who gets it below.\r\n%s\r\n", finding.m_subject.str(),
					CoopScripts::playerName(finding.m_receiver).str(),
					finding.m_canCopyTeam ? "Each player can get a copy of this reinforcement team.\r\n" : "");
				break;
			case CoopFinding::CHECK_SELF:
				text = "Wing It does not touch these. Double click to edit the script.\r\n\r\n";
				break;
			case CoopFinding::LOCAL_PLAYERS:
				text = "<Local Player> is a different player on each PC, which can cause a mismatch. Wing It replaces it with the coop players.\r\n\r\n";
				break;
			case CoopFinding::OWN_SCRIPTS:
				text = finding.m_done ? "Every coop player has an own script for this.\r\n\r\n" :
					"There are own scripts for this, but not for every coop player. Copy one of them for the missing player.\r\n\r\n";
				break;
		}
		text.concat(finding.m_details);
	}
	SetDlgItemText(IDC_COOP_DETAILS, text.str());

	Bool canCheck = false;
	for (Int item = list->GetNextItem(-1, LVNI_SELECTED); item >= 0; item = list->GetNextItem(item, LVNI_SELECTED))
	{
		const CoopFinding& finding = m_findings[list->GetItemData(item)];
		if (finding.m_checked || !finding.m_done)
			canCheck = true;
	}
	SetDlgItemText(IDC_COOP_CHECKED, areSelectedChecked() ? "Remove Chec&k" : "Mar&k as Checked");
	GetDlgItem(IDC_COOP_CHECKED)->EnableWindow(canCheck);
	GetDlgItem(IDC_COOP_EDIT)->EnableWindow(selected >= 0);
	GetDlgItem(IDC_COOP_GIVE)->EnableWindow(gift);
	GetDlgItem(IDC_COOP_GIVE_APPLY)->EnableWindow(gift);
	GetDlgItem(IDC_COOP_UNDO)->EnableWindow(m_undo != NULL);
	GetDlgItem(IDC_COOP_WINGIT)->EnableWindow(numPlayers > 1);
}

// Call after an edit with a copy of the sides from before. Takes the copy.
void CoopScriptsDialog::setUndo(SidesList *before)
{
	delete m_undo;
	m_undo = before;
	m_changed = true;
}

Bool CoopScriptsDialog::chooseBasePlayer()
{
	CoopBasePlayerDialog baseDlg(m_sides, false, this);
	if (baseDlg.DoModal() != IDOK)
		return false;

	// The objects on the map have to follow the name, so this is done in the map right away. Our sides are
	// those of the open script editor, which follows. Try it on a copy first, to not change only one of both.
	const AsciiString name = CoopScripts::playerName(1);
	SidesList test = m_sides;
	if (!PlayerListDlg::renamePlayer(test, baseDlg.getPlayer(), name) ||
			!PlayerListDlg::renamePlayerInMap(baseDlg.getPlayer(), name) ||
			m_sides.findSideInfo(name) == NULL)
	{
		AfxMessageBox("This player can't be renamed to CoopPlayer1.\n\n"
			"Either a team already is named CoopPlayer1 or teamCoopPlayer1, or the player was changed in the Player List "
			"while the script editor was open. In that case save the scripts and open the script editor again.", MB_OK | MB_ICONWARNING);
		return false;
	}

	// the state from before has the old name, which the map doesn't have anymore.
	delete m_undo;
	m_undo = NULL;
	m_changed = true;
	return true;
}

static void addCount(CString& text, Int count, const char *what)
{
	if (count == 0)
		return;
	CString line;
	line.Format("\n- %d %s", count, what);
	text += line;
}

static CString listLeftovers(const CoopRemoval& removal)
{
	const Int MAX_LINES = 15;
	const Int count = removal.m_leftovers.size();
	CString text;
	for (Int i = 0; i < count && i < MAX_LINES; i++)
	{
		text += "\n- ";
		text += removal.m_leftovers[i].str();
	}
	if (count > MAX_LINES)
	{
		CString more;
		more.Format("\n... and %d more", count - MAX_LINES);
		text += more;
	}
	return text;
}

Bool CoopScriptsDialog::removeExtraPlayers(Int wanted)
{
	// Try it on a copy first, to tell what it does.
	SidesList *after = new SidesList;
	*after = m_sides;
	CoopRemoval removal;
	CoopScripts::removePlayers(*after, wanted, removal);
	if (removal.isEmpty())
	{
		delete after;
		if (removal.m_leftovers.empty())
			return false;
		CString message;
		message.Format("These scripts mention a coop player above CoopPlayer%d, which the map doesn't have. "
			"Check them yourself:\n", wanted);
		message += listLeftovers(removal);
		AfxMessageBox(message, MB_OK | MB_ICONWARNING);
		return false;
	}

	CString text;
	text.Format("Go back to %d coop players? This removes:\n", wanted);
	addCount(text, removal.m_players, "players with their teams and build lists");
	addCount(text, removal.m_ownScripts, "scripts in the script lists of those players");
	addCount(text, removal.m_emptySlotScripts, "scripts for empty slots");
	addCount(text, removal.m_conditions, "conditions or condition groups that repeat those of CoopPlayer1");
	addCount(text, removal.m_actions, "actions that repeat those of CoopPlayer1");
	if (removal.m_returnedTeams > 0)
	{
		CString line;
		line.Format("\n\n%d other teams of those players go to CoopPlayer1.", removal.m_returnedTeams);
		text += line;
	}
	if (removal.m_objects > 0)
	{
		CString line;
		line.Format("\n\nWARNING: %d objects on the map belong to those players and will have no valid team. "
			"Delete them or give them to another team.", removal.m_objects);
		text += line;
	}
	if (!removal.m_leftovers.empty())
	{
		text += "\n\nThese scripts still mention a removed player and are not changed any further. Check them yourself:\n";
		text += listLeftovers(removal);
	}
	text += "\n\nUndo brings everything back.";
	if (AfxMessageBox(text, MB_YESNO | MB_ICONQUESTION) != IDYES)
	{
		delete after;
		return true;
	}

	// The rest of what Set Up Slots does, for the players that are left.
	AsciiString error;
	if (!CoopScripts::setUpPlayers(*after, wanted, error))
	{
		delete after;
		AfxMessageBox(error.str(), MB_OK | MB_ICONWARNING);
		return true;
	}
	SidesList *before = new SidesList;
	*before = m_sides;
	m_sides = *after;
	delete after;
	setUndo(before);
	refresh(false);	// all scripts are new objects now
	return true;
}

void CoopScriptsDialog::OnSetUpSlots()
{
	if (CoopScripts::countPlayers(m_sides) == 0 && !chooseBasePlayer())
		return;

	const Int wanted = ((CComboBox*)GetDlgItem(IDC_COOP_COUNT))->GetCurSel() + 2;
	const Int existing = CoopScripts::countPlayers(m_sides);
	if (wanted <= existing && removeExtraPlayers(wanted))
		return;

	if (wanted <= existing && CoopScripts::fixAlliances(m_sides, false) == 0 &&
			CoopScripts::addEmptySlotScripts(m_sides, false) == 0)
	{
		CString text;
		text.Format("The map already has %d coop players, their alliances are fine and empty slots are handled.", existing);
		AfxMessageBox(text, MB_OK | MB_ICONINFORMATION);
		return;
	}

	SidesList *before = new SidesList;
	*before = m_sides;
	AsciiString error;
	if (!CoopScripts::setUpPlayers(m_sides, wanted, error))
	{
		delete before;
		AfxMessageBox(error.str(), MB_OK | MB_ICONWARNING);
		refresh(true);
		return;
	}
	setUndo(before);
	refresh(true);
}

void CoopScriptsDialog::setAllTicks(Bool tick)
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	for (Int row = 0; row < list->GetItemCount(); row++)
	{
		if (m_findings[list->GetItemData(row)].canWing())
			list->SetItemState(row, tick ? TICKED_STATE : UNTICKED_STATE, LVIS_STATEIMAGEMASK);
	}
}

void CoopScriptsDialog::OnTickAll()
{
	setAllTicks(true);
}

void CoopScriptsDialog::OnTickNone()
{
	setAllTicks(false);
}

void CoopScriptsDialog::OnWingIt()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	CoopFindingVec ticked;
	for (Int row = 0; row < list->GetItemCount(); row++)
	{
		const CoopFinding& finding = m_findings[list->GetItemData(row)];
		if (finding.canWing() && isTicked(list, row))
			ticked.push_back(finding);
	}
	if (ticked.empty())
	{
		AfxMessageBox("Nothing is ticked that still has to be edited.", MB_OK | MB_ICONINFORMATION);
		return;
	}

	SidesList *before = new SidesList;
	*before = m_sides;
	for (size_t n = 0; n < ticked.size(); n++)
		CoopScripts::wingIt(m_sides, ticked[n]);
	setUndo(before);
	refresh(true);
}

void CoopScriptsDialog::OnUndoWing()
{
	if (m_undo == NULL)
		return;
	m_sides = *m_undo;
	delete m_undo;
	m_undo = NULL;
	refresh(false);	// all scripts are new objects now
}

void CoopScriptsDialog::OnEditScript()
{
	const Int selected = getSelected();
	if (selected < 0)
		return;

	SidesList *before = new SidesList;
	*before = m_sides;
	if (ScriptDialog::editScript(m_findings[selected].m_script))
	{
		setUndo(before);
		refresh(true);
	}
	else
		delete before;
}

void CoopScriptsDialog::OnGiveApply()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	const Int receiver = ((CComboBox*)GetDlgItem(IDC_COOP_GIVE))->GetCurSel() + 1;
	const Bool copyTeam = receiver > CoopScripts::countPlayers(m_sides);

	CoopFindingVec gifts;
	Int skipped = 0;
	for (Int row = list->GetNextItem(-1, LVNI_SELECTED); row >= 0; row = list->GetNextItem(row, LVNI_SELECTED))
	{
		const CoopFinding& finding = m_findings[list->GetItemData(row)];
		if (finding.m_kind != CoopFinding::FREE_STUFF || finding.m_done)
			continue;
		if (copyTeam && !finding.m_canCopyTeam)
			skipped++;
		else if (copyTeam || finding.m_receiver != receiver)
			gifts.push_back(finding);
	}

	if (!gifts.empty())
	{
		SidesList *before = new SidesList;
		*before = m_sides;
		for (size_t n = 0; n < gifts.size(); n++)
		{
			if (copyTeam)
				CoopScripts::copyTeamForEach(m_sides, gifts[n]);
			else
				CoopScripts::giveTo(m_sides, gifts[n], receiver);
		}
		setUndo(before);
		refresh(true);
	}
	if (skipped > 0)
		AfxMessageBox("Only reinforcement teams can be copied for each player. Other units exist only once, so one player has to get them.",
			MB_OK | MB_ICONINFORMATION);
}

Bool CoopScriptsDialog::areSelectedChecked()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	Bool found = false;
	for (Int row = list->GetNextItem(-1, LVNI_SELECTED); row >= 0; row = list->GetNextItem(row, LVNI_SELECTED))
	{
		const CoopFinding& finding = m_findings[list->GetItemData(row)];
		if (finding.m_checked)
			found = true;
		else if (!finding.m_done)
			return false;
	}
	return found;
}

void CoopScriptsDialog::OnMarkChecked()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	const Bool checked = !areSelectedChecked();
	CoopFindingVec selected;
	for (Int row = list->GetNextItem(-1, LVNI_SELECTED); row >= 0; row = list->GetNextItem(row, LVNI_SELECTED))
	{
		const CoopFinding& finding = m_findings[list->GetItemData(row)];
		if (finding.m_checked != checked && !(checked && finding.m_done))
			selected.push_back(finding);
	}
	if (selected.empty())
		return;

	SidesList *before = new SidesList;
	*before = m_sides;
	for (size_t n = 0; n < selected.size(); n++)
		CoopScripts::setChecked(m_sides, selected[n], checked);
	setUndo(before);
	refresh(true);
}

// The warning is red.
HBRUSH CoopScriptsDialog::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	HBRUSH brush = CDialog::OnCtlColor(pDC, pWnd, nCtlColor);
	if (pWnd->GetDlgCtrlID() == IDC_COOP_NOUNITS)
		pDC->SetTextColor(RGB(192, 0, 0));
	return brush;
}

void CoopScriptsDialog::OnCheckedList()
{
	refresh(true);
}

// These edit files next to the map, so they have nothing to do with the scripts or their undo.
void CoopScriptsDialog::OnMapSettings()
{
	CoopFiles::editMapSettings(this);
}

void CoopScriptsDialog::OnCampaign()
{
	CoopFiles::editCampaign(this);
}

void CoopScriptsDialog::OnDifficultyTeams()
{
	CoopBasePlayerDialog enemyDlg(m_sides, true, this);
	if (enemyDlg.DoModal() != IDOK)
		return;

	const AsciiString player = enemyDlg.getPlayer();
	AsciiString error;
	const Int missing = CoopScripts::addDifficultyTeams(m_sides, player, false, error);
	if (missing < 0)
	{
		AfxMessageBox(error.str(), MB_OK | MB_ICONWARNING);
		return;
	}
	if (missing == 0)
	{
		CString text;
		text.Format("%s already has its difficulty teams and the scripts that remove them.", player.str());
		AfxMessageBox(text, MB_OK | MB_ICONINFORMATION);
		return;
	}

	SidesList *before = new SidesList;
	*before = m_sides;
	CoopScripts::addDifficultyTeams(m_sides, player, true, error);
	setUndo(before);
	refresh(true);

	CString text;
	text.Format("Added the difficulty teams of %s and the scripts in its folder \"%s\".\n\n"
		"Put objects in team%s_Normal for Normal and Hard, and in team%s_Hard for Hard only. What is in the default team is there on every difficulty. "
		"Keep these buildings out of the build list of the player, or the computer may build them again.",
		player.str(), DIFFICULTY_FOLDER, player.str(), player.str());
	AfxMessageBox(text, MB_OK | MB_ICONINFORMATION);
}

void CoopScriptsDialog::OnHideDone()
{
	const Bool hideDone = ((CButton*)GetDlgItem(IDC_COOP_HIDEDONE))->GetCheck() == 1;
	::AfxGetApp()->WriteProfileInt(SCRIPT_DIALOG_SECTION, "CoopHideDone", hideDone ? 1 : 0);
	refresh(true);
}

void CoopScriptsDialog::OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	NM_LISTVIEW *change = (NM_LISTVIEW*)pNMHDR;
	if (!m_filling && (change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_SELECTED))
		updateButtons();
	*pResult = 0;
}

// Only what can be winged can be ticked.
void CoopScriptsDialog::OnItemChanging(NMHDR* pNMHDR, LRESULT* pResult)
{
	NM_LISTVIEW *change = (NM_LISTVIEW*)pNMHDR;
	*pResult = 0;
	if (m_filling || !(change->uChanged & LVIF_STATE) || (change->uNewState & LVIS_STATEIMAGEMASK) != TICKED_STATE)
		return;
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOP_LIST);
	if (!m_findings[list->GetItemData(change->iItem)].canWing())
		*pResult = 1;
}

void CoopScriptsDialog::OnDblclkList(NMHDR* /*pNMHDR*/, LRESULT* pResult)
{
	*pResult = 0;
	OnEditScript();
}

// Enter in the list edits the script instead of closing the dialog.
void CoopScriptsDialog::OnOK()
{
	if (GetFocus() == GetDlgItem(IDC_COOP_LIST))
		OnEditScript();
	else
		CDialog::OnOK();
}
