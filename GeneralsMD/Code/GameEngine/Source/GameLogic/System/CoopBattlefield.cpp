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

// CoopBattlefield.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 The battlefield of the skirmish AI of coop computer players.

#include "GameLogic/CoopBattlefield.h"

#include "Common/GameCommon.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/CoopMapInfo.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/CoopAllyAI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

namespace CoopBattlefield
{

static const Int NUM_AREA_POINTS = 12;
static const Int NUM_ROUTE_POINTS = 8;
static const Int MAX_ENEMY_LABELS = 4;	///< enemies at different start positions that get their own paths

static const UnsignedInt CHECK_FRAMES = 5 * LOGICFRAMES_PER_SECOND;
static const UnsignedInt MOVE_FRAMES = 30 * LOGICFRAMES_PER_SECOND;	///< least time between two moves

static const Real ENEMY_BASE_MOVED_DISTANCE = 400.0f;	///< the ally attacks another base if its center moved this far
static const Real ENEMY_BASE_CLUSTER_RADIUS = 600.0f;	///< structures this near the nearest one are one base
static const Real MIN_BASE_RADIUS = 150.0f;
static const Real INNER_PERIMETER_EXTRA = 100.0f;
static const Real OUTER_PERIMETER_EXTRA = 350.0f;
static const Real FLANK_BEND = 0.35f;			///< how far the Flank bends out, as part of the distance between the bases
static const Real BACKDOOR_BEND = -0.45f;	///< the Backdoor bends out to the other side
static const Real MAP_EDGE_MARGIN = 50.0f;
static const Real SEARCH_STEP = 50.0f;		///< for a point that a vehicle can reach
static const Int SEARCH_RINGS = 8;

static const UnsignedInt FIRST_WAYPOINT_ID = 0x40000000;	///< far above the waypoints of any map

static const char* const AREA_SUFFIXES[AREA_COUNT] =
{
	"MyInnerPerimeter",
	"MyOuterPerimeter",
	"EnemyInnerPerimeter",
	"EnemyOuterPerimeter",
	"CombatZone"
};

static const char* const ROUTE_NAMES[ROUTE_COUNT] = { SKIRMISH_CENTER, SKIRMISH_FLANK, SKIRMISH_BACKDOOR };

/// The paths of one ally into the bases of the enemies at one start position.
struct RouteBlock
{
	Int enemyLabel;	///< start position of the enemy, counted from 1 like in the path names
	Waypoint* points[ROUTE_COUNT][NUM_ROUTE_POINTS];
};

struct Field
{
	PolygonTrigger* areas[AREA_COUNT];
	RouteBlock blocks[MAX_ENEMY_LABELS];
	Int numBlocks;
	Bool hasAreas;
	Bool hasRoutes;
	Bool hasEnemyBase;
	Coord3D enemyBase;	///< where the areas and paths of the enemy are
	UnsignedInt nextCheckFrame;
	UnsignedInt lastMoveFrame;
};

static Field s_fields[MAX_SLOTS];

//-------------------------------------------------------------------------------------------------
void makeAreaName(Int sideIndex, Area area, AsciiString& name)
{
	name.format("CoopAI%d_%s", sideIndex + 1, AREA_SUFFIXES[area]);
}

//-------------------------------------------------------------------------------------------------
void makeRouteName(Int sideIndex, Route route, AsciiString& name)
{
	name.format("CoopAI%d_%s", sideIndex + 1, ROUTE_NAMES[route]);
}

//-------------------------------------------------------------------------------------------------
void reset()
{
	// The map owns the areas and waypoints and deletes them with the map.
	for (Int i = 0; i < MAX_SLOTS; ++i)
		memset(&s_fields[i], 0, sizeof(s_fields[i]));
}

//-------------------------------------------------------------------------------------------------
static Real distance2D(const Coord3D& a, const Coord3D& b)
{
	return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y));
}

//-------------------------------------------------------------------------------------------------
static Real computeBaseRadius(Player& player, const Coord3D& center)
{
	Real radius = MIN_BASE_RADIUS;
	for (BuildListInfo* info = player.getBuildList(); info; info = info->getNext())
	{
		if (info->getTemplateName().isNotEmpty())
			radius = max(radius, distance2D(*info->getLocation(), center));
	}
	return radius;
}

//-------------------------------------------------------------------------------------------------
static Bool isLiveObjectOf(const Object* obj, const Player& player)
{
	return obj->getControllingPlayer() == &player && !obj->isEffectivelyDead();
}

//-------------------------------------------------------------------------------------------------
static Bool isBaseStructure(const Object* obj)
{
	return obj->isKindOf(KINDOF_COMMANDCENTER) || obj->isKindOf(KINDOF_FS_FACTORY) || obj->isKindOf(KINDOF_FS_BARRACKS)
		|| obj->isKindOf(KINDOF_FS_POWER) || obj->isKindOf(KINDOF_FS_SUPPLY_CENTER);
}

//-------------------------------------------------------------------------------------------------
/// The base of the enemy that is nearest to the ally: the structures around its nearest production or
/// power building, or around its nearest structure if it has none of those.
static Bool findEnemyBase(const Player& enemy, const Coord3D& from, Coord3D& baseCenter, Real& baseRadius)
{
	const Object* nearest = nullptr;
	Bool nearestIsBase = FALSE;
	Real nearestDistance = 0.0f;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!isLiveObjectOf(obj, enemy) || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		const Bool isBase = isBaseStructure(obj);
		const Real dist = distance2D(*obj->getPosition(), from);
		if (!nearest || (isBase && !nearestIsBase) || (isBase == nearestIsBase && dist < nearestDistance))
		{
			nearest = obj;
			nearestIsBase = isBase;
			nearestDistance = dist;
		}
	}
	if (!nearest)
		return FALSE;

	const Coord3D nearestPos = *nearest->getPosition();
	Coord3D sum;
	sum.zero();
	Int count = 0;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!isLiveObjectOf(obj, enemy) || !obj->isKindOf(KINDOF_STRUCTURE))
			continue;
		if (distance2D(*obj->getPosition(), nearestPos) > ENEMY_BASE_CLUSTER_RADIUS)
			continue;
		sum.x += obj->getPosition()->x;
		sum.y += obj->getPosition()->y;
		++count;
	}
	baseCenter.x = sum.x / count;
	baseCenter.y = sum.y / count;
	baseCenter.z = TheTerrainLogic->getGroundHeight(baseCenter.x, baseCenter.y);

	baseRadius = MIN_BASE_RADIUS;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (isLiveObjectOf(obj, enemy) && obj->isKindOf(KINDOF_STRUCTURE) && distance2D(*obj->getPosition(), nearestPos) <= ENEMY_BASE_CLUSTER_RADIUS)
			baseRadius = max(baseRadius, distance2D(*obj->getPosition(), baseCenter));
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// A ground unit of the ally that tells which points its army can reach: a vehicle if it has one.
static Object* findScout(const Player& player)
{
	Object* scout = nullptr;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!isLiveObjectOf(obj, player) || !obj->getAIUpdateInterface())
			continue;
		if (obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_AIRCRAFT))
			continue;
		if (obj->isKindOf(KINDOF_VEHICLE))
			return obj;
		if (!scout && obj->isKindOf(KINDOF_INFANTRY))
			scout = obj;
	}
	return scout;
}

//-------------------------------------------------------------------------------------------------
static void clampToMap(Coord3D& pos)
{
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	pos.x = clamp(extent.lo.x + MAP_EDGE_MARGIN, pos.x, extent.hi.x - MAP_EDGE_MARGIN);
	pos.y = clamp(extent.lo.y + MAP_EDGE_MARGIN, pos.y, extent.hi.y - MAP_EDGE_MARGIN);
}

//-------------------------------------------------------------------------------------------------
static Bool isReachable(Object& scout, const Coord3D& pos)
{
	const LocomotorSet& locomotors = scout.getAIUpdateInterface()->getLocomotorSet();
	Coord3D testPos = pos;
	return TheAI->pathfinder()->validMovementPosition(FALSE, LAYER_GROUND, locomotors, &testPos)
		&& TheAI->pathfinder()->clientSafeQuickDoesPathExist(locomotors, scout.getPosition(), &testPos);
}

//-------------------------------------------------------------------------------------------------
/// Moves the point to the nearest spot that the scout can reach. Keeps it if there is none nearby;
/// the units then find their own way around it.
static void moveToReachable(Object* scout, Coord3D& pos)
{
	clampToMap(pos);
	if (scout && !isReachable(*scout, pos))
	{
		for (Int ring = 1; ring <= SEARCH_RINGS; ++ring)
		{
			const Real radius = ring * SEARCH_STEP;
			const Int numSteps = 4 * ring + 4;
			for (Int step = 0; step < numSteps; ++step)
			{
				const Real angle = 2.0f * PI * step / numSteps;
				Coord3D test = pos;
				test.x += radius * Cos(angle);
				test.y += radius * Sin(angle);
				clampToMap(test);
				if (isReachable(*scout, test))
				{
					pos = test;
					ring = SEARCH_RINGS;
					break;
				}
			}
		}
	}
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
}

//-------------------------------------------------------------------------------------------------
static void setCircle(PolygonTrigger& area, const Coord3D& center, Real radius)
{
	for (Int i = 0; i < NUM_AREA_POINTS; ++i)
	{
		const Real angle = 2.0f * PI * i / NUM_AREA_POINTS;
		ICoord3D point;
		point.x = REAL_TO_INT_FLOOR(center.x + radius * Cos(angle));
		point.y = REAL_TO_INT_FLOOR(center.y + radius * Sin(angle));
		point.z = REAL_TO_INT_FLOOR(TheTerrainLogic->getGroundHeight((Real)point.x, (Real)point.y));
		area.setPoint(point, i);
	}
}

//-------------------------------------------------------------------------------------------------
static void placeArea(Field& field, Int sideIndex, Area area, const Coord3D& center, Real radius)
{
	if (!field.areas[area])
	{
		AsciiString name;
		makeAreaName(sideIndex, area, name);
		PolygonTrigger* trigger = newInstance(PolygonTrigger)(NUM_AREA_POINTS);
		trigger->setTriggerName(name);
		PolygonTrigger::addPolygonTrigger(trigger);
		field.areas[area] = trigger;
	}
	setCircle(*field.areas[area], center, radius);
}

//-------------------------------------------------------------------------------------------------
static Bool mapHasPath(const AsciiString& label)
{
	for (Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
	{
		if (way->getPathLabel1() == label || way->getPathLabel2() == label || way->getPathLabel3() == label)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// The paths of the ally into the bases of the enemies at that start position. Makes them the first time.
static RouteBlock* findRouteBlock(Field& field, Int sideIndex, Int enemyLabel)
{
	for (Int i = 0; i < field.numBlocks; ++i)
	{
		if (field.blocks[i].enemyLabel == enemyLabel)
			return &field.blocks[i];
	}

	Waypoint* listHead = TheTerrainLogic->getFirstWaypoint();
	if (field.numBlocks >= MAX_ENEMY_LABELS || !listHead)
		return nullptr;

	const Int blockIndex = field.numBlocks++;
	RouteBlock& block = field.blocks[blockIndex];
	block.enemyLabel = enemyLabel;

	Coord3D origin;
	origin.zero();
	for (Int route = 0; route < ROUTE_COUNT; ++route)
	{
		// The first paths are also the ones that the skirmish AI uses to place its base defenses, unless
		// the map has paths of that name itself.
		AsciiString ownLabel;
		if (blockIndex == 0)
		{
			ownLabel.format("%s%d", ROUTE_NAMES[route], sideIndex + 1);
			if (mapHasPath(ownLabel))
				ownLabel.clear();
		}
		AsciiString attackLabel;
		makeRouteName(sideIndex, (Route)route, attackLabel);
		AsciiString label;
		label.format("%s%d", attackLabel.str(), enemyLabel);

		for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
		{
			const WaypointID id = (WaypointID)(FIRST_WAYPOINT_ID + (sideIndex << 16) + (blockIndex << 8) + (route << 4) + i);
			AsciiString name;
			name.format("%s_%d", label.str(), i + 1);
			Waypoint* way = newInstance(Waypoint)(id, name, &origin, ownLabel, label, AsciiString::TheEmptyString, FALSE);

			// Into the list of the map, which deletes it with the map.
			way->setNext(listHead->getNext());
			listHead->setNext(way);

			block.points[route][i] = way;
			if (i > 0)
				block.points[route][i - 1]->addLink(way);
		}
	}
	return &block;
}

//-------------------------------------------------------------------------------------------------
/// Point t (0 to 1) of a curve from the base of the ally to the enemy base, bent sideways by bend.
static Coord3D getRoutePoint(const Coord3D& from, const Coord3D& to, Real bend, Real t)
{
	Coord3D control;
	control.x = (from.x + to.x) * 0.5f - (to.y - from.y) * bend;
	control.y = (from.y + to.y) * 0.5f + (to.x - from.x) * bend;
	const Real u = 1.0f - t;
	Coord3D pos;
	pos.x = u * u * from.x + 2.0f * u * t * control.x + t * t * to.x;
	pos.y = u * u * from.y + 2.0f * u * t * control.y + t * t * to.y;
	pos.z = 0.0f;
	return pos;
}

//-------------------------------------------------------------------------------------------------
static void placeRoutes(RouteBlock& block, Object* scout, const Coord3D& base, Real baseRadius, const Coord3D& enemyBase)
{
	const Real bends[ROUTE_COUNT] = { 0.0f, FLANK_BEND, BACKDOOR_BEND };
	const Real dist = max(distance2D(base, enemyBase), 1.0f);

	// The paths start at the edge of the base, so that the skirmish AI can tell from the first point
	// which way the base defenses must face.
	const Real start = min(0.3f, (baseRadius + INNER_PERIMETER_EXTRA) / dist);
	for (Int route = 0; route < ROUTE_COUNT; ++route)
	{
		for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
		{
			const Real t = start + (1.0f - start) * i / (NUM_ROUTE_POINTS - 1);
			Coord3D pos = getRoutePoint(base, enemyBase, bends[route], t);
			moveToReachable(scout, pos);
			block.points[route][i]->setLocation(pos);
		}
	}
}

//-------------------------------------------------------------------------------------------------
static void updateAlly(Player& player, Int sideIndex, Field& field, UnsignedInt frame)
{
	Coord3D base;
	if (!player.getAiBaseCenter(&base))
		return;
	base.z = TheTerrainLogic->getGroundHeight(base.x, base.y);
	const Real baseRadius = computeBaseRadius(player, base);

	Player* enemy = player.getCurrentEnemy();
	Coord3D enemyBase;
	Real enemyRadius = MIN_BASE_RADIUS;
	const Bool hasEnemyBase = enemy && findEnemyBase(*enemy, base, enemyBase, enemyRadius);

	if (!field.hasAreas)
	{
		// The enemy areas are needed by the scripts from the start, so they wait at the base until there is an enemy.
		placeArea(field, sideIndex, AREA_MY_INNER_PERIMETER, base, baseRadius + INNER_PERIMETER_EXTRA);
		placeArea(field, sideIndex, AREA_MY_OUTER_PERIMETER, base, baseRadius + OUTER_PERIMETER_EXTRA);
		placeArea(field, sideIndex, AREA_ENEMY_INNER_PERIMETER, base, 0.0f);
		placeArea(field, sideIndex, AREA_ENEMY_OUTER_PERIMETER, base, 0.0f);
		placeArea(field, sideIndex, AREA_COMBAT_ZONE, base, baseRadius + OUTER_PERIMETER_EXTRA);
		field.hasAreas = TRUE;
	}

	if (!hasEnemyBase)
		return;

	const Bool baseMoved = !field.hasEnemyBase || distance2D(enemyBase, field.enemyBase) > ENEMY_BASE_MOVED_DISTANCE;
	if (field.hasRoutes && !baseMoved)
		return;
	if (field.hasRoutes && frame < field.lastMoveFrame + MOVE_FRAMES)
		return;

	Object* scout = findScout(player);
	if (!scout)
		return;	// Tried again at the next check.

	const Int enemyLabel = enemy->getMpStartIndex() + 1;
	RouteBlock* block = findRouteBlock(field, sideIndex, enemyLabel);
	if (!block)
		return;

	placeRoutes(*block, scout, base, baseRadius, enemyBase);

	const Real dist = distance2D(base, enemyBase);
	placeArea(field, sideIndex, AREA_MY_INNER_PERIMETER, base, baseRadius + INNER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_MY_OUTER_PERIMETER, base, baseRadius + OUTER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_ENEMY_INNER_PERIMETER, enemyBase, enemyRadius + INNER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_ENEMY_OUTER_PERIMETER, enemyBase, enemyRadius + OUTER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_COMBAT_ZONE, *block->points[ROUTE_CENTER][NUM_ROUTE_POINTS / 2]->getLocation(),
		clamp(250.0f, dist * 0.2f, 700.0f));

	field.hasRoutes = TRUE;
	field.hasEnemyBase = TRUE;
	field.enemyBase = enemyBase;
	field.lastMoveFrame = frame;

	DEBUG_LOG(("CoopBattlefield - CoopPlayer%d attacks the base at (%.0f, %.0f) of %s", sideIndex + 1,
		enemyBase.x, enemyBase.y, TheNameKeyGenerator->keyToName(enemy->getPlayerNameKey()).str()));
}

//-------------------------------------------------------------------------------------------------
void update()
{
	if (!TheGameInfo)
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	AsciiString sideName;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		CoopMapInfo::makeSideName(sideIndex + 1, sideName);
		if (!CoopAllyAI::isAllySide(sideName))
			continue;

		Field& field = s_fields[sideIndex];
		if (frame < field.nextCheckFrame)
			continue;
		field.nextCheckFrame = frame + CHECK_FRAMES;

		Player* player = ThePlayerList->findPlayerWithNameKey(NAMEKEY(sideName));
		if (player && player->isPlayerActive())
			updateAlly(*player, sideIndex, field, frame);
	}
}

}

#endif // ENABLE_COOP_CAMPAIGN
