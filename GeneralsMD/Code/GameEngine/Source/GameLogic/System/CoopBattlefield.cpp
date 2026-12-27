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

#include <climits>
#include <queue>

namespace CoopBattlefield
{

static const Int NUM_AREA_POINTS = 12;
static const Int NUM_ROUTE_POINTS = 16;	///< at most 16, see the waypoint ids
static const Int MAX_ENEMY_LABELS = 4;	///< enemies at different start positions that get their own paths

static const UnsignedInt CHECK_FRAMES = 5 * LOGICFRAMES_PER_SECOND;
static const UnsignedInt MOVE_FRAMES = 30 * LOGICFRAMES_PER_SECOND;	///< least time between two moves

static const Real ENEMY_BASE_MOVED_DISTANCE = 400.0f;	///< the ally attacks another base if its center moved this far
static const Real ENEMY_BASE_CLUSTER_RADIUS = 600.0f;	///< structures this near the nearest one are one base
static const Real MIN_BASE_RADIUS = 150.0f;
static const Real INNER_PERIMETER_EXTRA = 100.0f;
static const Real OUTER_PERIMETER_EXTRA = 350.0f;
static const Real MAP_EDGE_MARGIN = 50.0f;
static const Real SEARCH_STEP = 50.0f;		///< for a point that a vehicle can reach
static const Int SEARCH_RINGS = 8;

// The paths are found on a coarse grid of the map made from the pathfinder, where structures, cliffs
// and water are blocked. Each path follows a guide: a curve from the base of the ally to the enemy
// base like the paths of skirmish maps, bent more or less to one side. The guides are picked where
// the map has ground for them, so where one side is all water or cliffs, two paths take the other side
// at different distances. Off the guide, along obstacles and away from the waypoint paths of the map,
// which mostly follow its roads, cells cost more, and each path keeps away from those found before it.
static const Int MAX_GRID_SIZE = 160;					///< cells along the longer side of the map at most
static const Real MIN_GRID_CELL_SIZE = 40.0f;
static const Int STEP_COST = 10;
static const Int DIAGONAL_STEP_COST = 14;
static const Int NARROW_COSTS[] = { 12, 6, 2 };	///< for a cell 1, 2 and 3 cells from a blocked one: paths go through the middle of gaps
static const Int OFF_ROAD_COST = 4;					///< for a cell away from the waypoint paths of the map
static const Int GUIDE_COST = 12;						///< for a cell one guide width away from the guide, more farther away
static const Real GUIDE_COST_LIMIT = 4.0f;		///< in guide widths
static const Real GUIDE_WIDTH_PART = 0.12f;		///< of the distance between the bases
static const Real MIN_GUIDE_WIDTH = 250.0f;
static const Int NUM_GUIDE_POINTS = 25;
static const Real GUIDE_BENDS[] = { -0.9f, -0.65f, -0.45f, -0.25f, 0.25f, 0.45f, 0.65f, 0.9f };
static const Real PREFERRED_BEND = 0.45f;
static const Real MIN_BEND_GAP = 0.35f;			///< two paths on the same side bend at least this differently
static const Real GOOD_GROUND_PART = 0.6f;		///< a guide with this part of its points on open ground can be followed
static const Real FAIR_GROUND_PART = 0.5f;
static const Int OTHER_PATH_COST = 40;				///< for a cell on a path found before, less farther away from it
static const Real PATH_SPACING_PART = 0.2f;	///< of the distance between the bases
static const Real MIN_PATH_SPACING = 300.0f;
static const Real MAX_PATH_SPACING = 900.0f;
static const Real MAX_DETOUR = 1.8f;					///< a path longer than this many times the Center follows its guide less
static const Real GOAL_RADIUS = 150.0f;			///< a path ends this near the open cell nearest to the enemy base
static const Int OPEN_CELL_SEARCH = 12;			///< cells around a base searched for an open cell
static const Real TRACE_STEP = 10.0f;				///< the straight line between two waypoints is checked this often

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
			radius = std::max(radius, distance2D(*info->getLocation(), center));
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
		|| obj->isKindOf(KINDOF_FS_WARFACTORY) || obj->isKindOf(KINDOF_FS_POWER) || obj->isKindOf(KINDOF_FS_SUPPLY_CENTER);
}

//-------------------------------------------------------------------------------------------------
/// The base of the enemy that is nearest to the ally: its production, power and supply buildings around
/// the nearest of them, or the structures around its nearest structure if it has none of those. Traps
/// and defenses out in the field are not part of it.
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
		if (!isLiveObjectOf(obj, enemy) || !obj->isKindOf(KINDOF_STRUCTURE) || (nearestIsBase && !isBaseStructure(obj)))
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
		if (isLiveObjectOf(obj, enemy) && obj->isKindOf(KINDOF_STRUCTURE) && (!nearestIsBase || isBaseStructure(obj))
			&& distance2D(*obj->getPosition(), nearestPos) <= ENEMY_BASE_CLUSTER_RADIUS)
			baseRadius = std::max(baseRadius, distance2D(*obj->getPosition(), baseCenter));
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
	pos.x = std::clamp(pos.x, extent.lo.x + MAP_EDGE_MARGIN, extent.hi.x - MAP_EDGE_MARGIN);
	pos.y = std::clamp(pos.y, extent.lo.y + MAP_EDGE_MARGIN, extent.hi.y - MAP_EDGE_MARGIN);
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
/// TRUE if the units of the locomotors can stand there, on the ground or on a bridge.
static Bool isWalkable(const LocomotorSet& locomotors, Real x, Real y)
{
	Coord3D pos;
	pos.x = x;
	pos.y = y;
	pos.z = TheTerrainLogic->getGroundHeight(x, y);
	const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&pos);
	return TheAI->pathfinder()->validMovementPosition(FALSE, layer, locomotors, &pos);
}

//-------------------------------------------------------------------------------------------------
/// TRUE if nothing blocks the straight line between the two points.
static Bool isClearLine(const LocomotorSet& locomotors, const Coord3D& from, const Coord3D& to)
{
	const Int numSteps = std::max(1, (Int)(distance2D(from, to) / TRACE_STEP));
	for (Int i = 1; i < numSteps; ++i)
	{
		const Real t = (Real)i / numSteps;
		if (!isWalkable(locomotors, from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
struct Grid
{
	Real originX;
	Real originY;
	Real cellSize;
	Int width;
	Int height;
	std::vector<UnsignedByte> isOpen;
	std::vector<Int> cost;	///< of entering the cell, without the step itself

	Int getNumCells() const { return width * height; }
	Int getIndex(Int x, Int y) const { return y * width + x; }
	Bool isInside(Int x, Int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
	Bool isOpenAt(Int x, Int y) const { return isInside(x, y) && isOpen[getIndex(x, y)] != 0; }
	Int getCellAt(const Coord3D& pos) const
	{
		const Int x = std::clamp((Int)((pos.x - originX) / cellSize), 0, width - 1);
		const Int y = std::clamp((Int)((pos.y - originY) / cellSize), 0, height - 1);
		return getIndex(x, y);
	}

	Coord3D getCenter(Int index) const
	{
		Coord3D pos;
		pos.x = originX + ((index % width) + 0.5f) * cellSize;
		pos.y = originY + ((index / width) + 0.5f) * cellSize;
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		return pos;
	}
};

//-------------------------------------------------------------------------------------------------
/// Distance of each cell to the nearest blocked cell or the edge of the map, in cells.
static void computeClearance(const Grid& grid, std::vector<Int>& clearance)
{
	const Int numCells = grid.getNumCells();
	const Int farAway = grid.width + grid.height;
	clearance.assign(numCells, farAway);
	for (Int y = 0; y < grid.height; ++y)
	{
		for (Int x = 0; x < grid.width; ++x)
		{
			const Int index = grid.getIndex(x, y);
			if (!grid.isOpen[index])
				clearance[index] = 0;
			else if (x == 0 || y == 0 || x == grid.width - 1 || y == grid.height - 1)
				clearance[index] = 1;
		}
	}
	// Two passes over the grid, one from each corner.
	static const Int forward[4][2] = { { -1, 0 }, { 0, -1 }, { -1, -1 }, { 1, -1 } };
	for (Int y = 0; y < grid.height; ++y)
	{
		for (Int x = 0; x < grid.width; ++x)
		{
			Int& value = clearance[grid.getIndex(x, y)];
			for (Int k = 0; k < 4; ++k)
			{
				if (grid.isInside(x + forward[k][0], y + forward[k][1]))
					value = std::min(value, clearance[grid.getIndex(x + forward[k][0], y + forward[k][1])] + 1);
			}
		}
	}
	for (Int y = grid.height - 1; y >= 0; --y)
	{
		for (Int x = grid.width - 1; x >= 0; --x)
		{
			Int& value = clearance[grid.getIndex(x, y)];
			for (Int k = 0; k < 4; ++k)
			{
				if (grid.isInside(x - forward[k][0], y - forward[k][1]))
					value = std::min(value, clearance[grid.getIndex(x - forward[k][0], y - forward[k][1])] + 1);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// The cells along the waypoint paths of the map, which mostly follow its roads. The paths of the
/// allies themselves do not count.
static void markRoads(const Grid& grid, std::vector<UnsignedByte>& isRoad)
{
	isRoad.assign(grid.getNumCells(), 0);
	for (Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
	{
		if (way->getID() >= FIRST_WAYPOINT_ID)
			continue;
		const Coord3D* from = way->getLocation();
		for (Int i = 0; i < way->getNumLinks(); ++i)
		{
			const Waypoint* link = way->getLink(i);
			if (!link || link->getID() >= FIRST_WAYPOINT_ID)
				continue;
			const Coord3D* to = link->getLocation();
			const Int numSteps = std::max(1, (Int)(distance2D(*from, *to) / (grid.cellSize * 0.5f)));
			for (Int step = 0; step <= numSteps; ++step)
			{
				Coord3D pos;
				const Real t = (Real)step / numSteps;
				pos.x = from->x + (to->x - from->x) * t;
				pos.y = from->y + (to->y - from->y) * t;
				pos.z = 0.0f;
				const Int index = grid.getCellAt(pos);
				const Int cellX = index % grid.width;
				const Int cellY = index / grid.width;
				for (Int dy = -1; dy <= 1; ++dy)
				{
					for (Int dx = -1; dx <= 1; ++dx)
					{
						if (grid.isInside(cellX + dx, cellY + dy))
							isRoad[grid.getIndex(cellX + dx, cellY + dy)] = 1;
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// A cell is open if its center and most of its quarters are walkable.
static void buildGrid(Grid& grid, const LocomotorSet& locomotors)
{
	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	const Real sizeX = extent.hi.x - extent.lo.x;
	const Real sizeY = extent.hi.y - extent.lo.y;
	grid.cellSize = std::max(MIN_GRID_CELL_SIZE, std::max(sizeX, sizeY) / MAX_GRID_SIZE);
	grid.originX = extent.lo.x;
	grid.originY = extent.lo.y;
	grid.width = std::max(1, (Int)(sizeX / grid.cellSize));
	grid.height = std::max(1, (Int)(sizeY / grid.cellSize));
	const Int numCells = grid.getNumCells();
	grid.isOpen.assign(numCells, 0);
	grid.cost.assign(numCells, 0);

	const Real quarter = grid.cellSize * 0.25f;
	for (Int index = 0; index < numCells; ++index)
	{
		const Coord3D center = grid.getCenter(index);
		if (!isWalkable(locomotors, center.x, center.y))
			continue;
		Int numBlocked = 0;
		numBlocked += isWalkable(locomotors, center.x - quarter, center.y - quarter) ? 0 : 1;
		numBlocked += isWalkable(locomotors, center.x + quarter, center.y - quarter) ? 0 : 1;
		numBlocked += isWalkable(locomotors, center.x - quarter, center.y + quarter) ? 0 : 1;
		numBlocked += isWalkable(locomotors, center.x + quarter, center.y + quarter) ? 0 : 1;
		grid.isOpen[index] = numBlocked < 2 ? 1 : 0;
	}

	std::vector<Int> clearance;
	computeClearance(grid, clearance);
	std::vector<UnsignedByte> isRoad;
	markRoads(grid, isRoad);
	for (Int index = 0; index < numCells; ++index)
	{
		if (!grid.isOpen[index])
			continue;
		const Int cells = clearance[index];
		grid.cost[index] = (cells >= 1 && cells <= (Int)ARRAY_SIZE(NARROW_COSTS) ? NARROW_COSTS[cells - 1] : 0)
			+ (isRoad[index] ? 0 : OFF_ROAD_COST);
	}
}

//-------------------------------------------------------------------------------------------------
/// The open cell nearest to the point, -1 if there is none within maxRings cells.
static Int findOpenCell(const Grid& grid, const Coord3D& pos, Int maxRings = OPEN_CELL_SEARCH)
{
	const Int cell = grid.getCellAt(pos);
	const Int cellX = cell % grid.width;
	const Int cellY = cell / grid.width;
	for (Int ring = 0; ring <= maxRings; ++ring)
	{
		Int best = -1;
		Real bestDistance = 0.0f;
		for (Int dy = -ring; dy <= ring; ++dy)
		{
			for (Int dx = -ring; dx <= ring; ++dx)
			{
				if (std::max(abs(dx), abs(dy)) != ring || !grid.isOpenAt(cellX + dx, cellY + dy))
					continue;
				const Int index = grid.getIndex(cellX + dx, cellY + dy);
				const Real dist = distance2D(grid.getCenter(index), pos);
				if (best < 0 || dist < bestDistance)
				{
					best = index;
					bestDistance = dist;
				}
			}
		}
		if (best >= 0)
			return best;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
/// A* from the start cell to any open cell within the goal radius. extraCost is added to the cost of
/// the cells. The cells of the path go into path, from the start to the goal.
static Bool findGridPath(const Grid& grid, Int start, const Coord3D& goal, Real goalRadius, const std::vector<Int>& extraCost,
	std::vector<Int>& path)
{
	typedef std::pair<Int, Int> Entry;	///< estimated cost, cell
	const Int numCells = grid.getNumCells();
	std::vector<Int> costSoFar(numCells, INT_MAX);
	std::vector<Int> cameFrom(numCells, -1);
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry> > open;

	costSoFar[start] = 0;
	open.push(Entry(0, start));
	Int reached = -1;
	while (!open.empty())
	{
		const Entry entry = open.top();
		open.pop();
		const Int index = entry.second;
		if (distance2D(grid.getCenter(index), goal) <= goalRadius)
		{
			reached = index;
			break;
		}
		const Int x = index % grid.width;
		const Int y = index / grid.width;
		for (Int dy = -1; dy <= 1; ++dy)
		{
			for (Int dx = -1; dx <= 1; ++dx)
			{
				if ((dx == 0 && dy == 0) || !grid.isOpenAt(x + dx, y + dy))
					continue;
				// No cutting of corners past blocked cells.
				if (dx != 0 && dy != 0 && (!grid.isOpenAt(x + dx, y) || !grid.isOpenAt(x, y + dy)))
					continue;
				const Int next = grid.getIndex(x + dx, y + dy);
				const Int cost = costSoFar[index] + (dx != 0 && dy != 0 ? DIAGONAL_STEP_COST : STEP_COST) + grid.cost[next] + extraCost[next];
				if (cost >= costSoFar[next])
					continue;
				costSoFar[next] = cost;
				cameFrom[next] = index;
				const Real nextGoalDistance = std::max(0.0f, distance2D(grid.getCenter(next), goal) - goalRadius);
				open.push(Entry(cost + (Int)(nextGoalDistance / grid.cellSize * STEP_COST), next));
			}
		}
	}
	if (reached < 0)
		return FALSE;

	path.clear();
	for (Int index = reached; index >= 0; index = cameFrom[index])
		path.push_back(index);
	std::reverse(path.begin(), path.end());
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
static Real getPathLength(const Grid& grid, const std::vector<Int>& path)
{
	Real length = 0.0f;
	for (size_t i = 1; i < path.size(); ++i)
		length += distance2D(grid.getCenter(path[i - 1]), grid.getCenter(path[i]));
	return length;
}

//-------------------------------------------------------------------------------------------------
/// Part (0 to 1) of the cost of a path that a cell gets: none in the bases, where all paths meet.
static Real getPathCostPart(const Coord3D& pos, const Coord3D& base, Real baseRadius, const Coord3D& enemyBase, Real enemyRadius)
{
	const Real fromBase = distance2D(pos, base) - baseRadius;
	const Real fromEnemyBase = distance2D(pos, enemyBase) - enemyRadius;
	return std::clamp(std::min(fromBase, fromEnemyBase) / OUTER_PERIMETER_EXTRA, 0.0f, 1.0f);
}

//-------------------------------------------------------------------------------------------------
/// Makes the cells near the path cost more, so that the next path takes another way.
static void addPathCost(const Grid& grid, const std::vector<Int>& path, Real spacing, const Coord3D& base, Real baseRadius,
	const Coord3D& enemyBase, Real enemyRadius, std::vector<Int>& extraCost)
{
	const Int numCells = grid.getNumCells();
	std::vector<Real> nearest(numCells, spacing);
	const Int reach = (Int)(spacing / grid.cellSize) + 1;
	for (size_t i = 0; i < path.size(); ++i)
	{
		const Int pathX = path[i] % grid.width;
		const Int pathY = path[i] / grid.width;
		for (Int y = std::max(0, pathY - reach); y <= std::min(grid.height - 1, pathY + reach); ++y)
		{
			for (Int x = std::max(0, pathX - reach); x <= std::min(grid.width - 1, pathX + reach); ++x)
			{
				const Real dist = sqrtf((Real)(sqr(x - pathX) + sqr(y - pathY))) * grid.cellSize;
				Real& cellNearest = nearest[grid.getIndex(x, y)];
				cellNearest = std::min(cellNearest, dist);
			}
		}
	}
	for (Int index = 0; index < numCells; ++index)
	{
		if (nearest[index] >= spacing)
			continue;
		const Real part = getPathCostPart(grid.getCenter(index), base, baseRadius, enemyBase, enemyRadius);
		extraCost[index] += (Int)(OTHER_PATH_COST * (1.0f - nearest[index] / spacing) * part);
	}
}

//-------------------------------------------------------------------------------------------------
/// Part (0 to 1) of the middle of the guide that is on open ground.
static Real getGuideGroundPart(const Grid& grid, const Coord3D& base, const Coord3D& enemyBase, Real bend)
{
	static const Int NUM_SAMPLES = 40;
	Int numOpen = 0;
	Int numSamples = 0;
	for (Int i = 4; i <= NUM_SAMPLES - 4; ++i)
	{
		const Coord3D pos = getRoutePoint(base, enemyBase, bend, (Real)i / NUM_SAMPLES);
		numOpen += findOpenCell(grid, pos, 1) >= 0 ? 1 : 0;
		++numSamples;
	}
	return (Real)numOpen / numSamples;
}

//-------------------------------------------------------------------------------------------------
/// The bends of the guides of the Center, Flank and Backdoor. The Center goes straight, the Flank and
/// the Backdoor go around on both sides, or both on the side that has ground for them.
static void chooseBends(const Grid& grid, const Coord3D& base, const Coord3D& enemyBase, Real bends[ROUTE_COUNT])
{
	Real groundParts[ARRAY_SIZE(GUIDE_BENDS)];
	for (Int i = 0; i < (Int)ARRAY_SIZE(GUIDE_BENDS); ++i)
		groundParts[i] = getGuideGroundPart(grid, base, enemyBase, GUIDE_BENDS[i]);

	// On each side the bend nearest to the preferred one that has ground for it.
	Int bestOnSide[2] = { -1, -1 };	///< left (positive bends), right
	for (Int i = 0; i < (Int)ARRAY_SIZE(GUIDE_BENDS); ++i)
	{
		const Int side = GUIDE_BENDS[i] > 0.0f ? 0 : 1;
		Int& best = bestOnSide[side];
		const Bool isGood = groundParts[i] >= GOOD_GROUND_PART;
		const Real miss = fabs(fabs(GUIDE_BENDS[i]) - PREFERRED_BEND);
		if (best < 0)
		{
			best = i;
			continue;
		}
		const Bool isBestGood = groundParts[best] >= GOOD_GROUND_PART;
		if ((isGood && !isBestGood) || (isGood == isBestGood && miss < fabs(fabs(GUIDE_BENDS[best]) - PREFERRED_BEND)))
			best = i;
	}

	bends[ROUTE_CENTER] = 0.0f;
	bends[ROUTE_FLANK] = PREFERRED_BEND;
	bends[ROUTE_BACKDOOR] = -PREFERRED_BEND;
	const Bool isLeftGood = groundParts[bestOnSide[0]] >= GOOD_GROUND_PART;
	const Bool isRightGood = groundParts[bestOnSide[1]] >= GOOD_GROUND_PART;
	if (isLeftGood && isRightGood)
	{
		bends[ROUTE_FLANK] = GUIDE_BENDS[bestOnSide[0]];
		bends[ROUTE_BACKDOOR] = GUIDE_BENDS[bestOnSide[1]];
		return;
	}
	if (!isLeftGood && !isRightGood)
		return;

	// Only one side has ground: the Flank and the Backdoor both go there, the Backdoor farther out.
	const Int goodSide = isLeftGood ? 0 : 1;
	const Real flankBend = GUIDE_BENDS[bestOnSide[goodSide]];
	bends[ROUTE_FLANK] = flankBend;
	bends[ROUTE_BACKDOOR] = -flankBend;
	for (Int i = 0; i < (Int)ARRAY_SIZE(GUIDE_BENDS); ++i)
	{
		const Bool isOnGoodSide = (GUIDE_BENDS[i] > 0.0f) == (goodSide == 0);
		if (isOnGoodSide && fabs(GUIDE_BENDS[i]) >= fabs(flankBend) + MIN_BEND_GAP && groundParts[i] >= FAIR_GROUND_PART)
			bends[ROUTE_BACKDOOR] = GUIDE_BENDS[i];	// the bends go outward, so the last one is the farthest
	}
}

//-------------------------------------------------------------------------------------------------
static Real distanceToSegment(const Coord3D& pos, const Coord3D& a, const Coord3D& b)
{
	const Real dx = b.x - a.x;
	const Real dy = b.y - a.y;
	const Real lengthSqr = dx * dx + dy * dy;
	const Real t = lengthSqr > 0.0f ? std::clamp(((pos.x - a.x) * dx + (pos.y - a.y) * dy) / lengthSqr, 0.0f, 1.0f) : 0.0f;
	return sqrtf(sqr(pos.x - (a.x + dx * t)) + sqr(pos.y - (a.y + dy * t)));
}

//-------------------------------------------------------------------------------------------------
/// The cost of each open cell for its distance from the guide of a path.
static void computeGuideCost(const Grid& grid, const Coord3D& base, const Coord3D& enemyBase, Real bend, Real width,
	std::vector<Int>& guideCost)
{
	Coord3D points[NUM_GUIDE_POINTS];
	for (Int i = 0; i < NUM_GUIDE_POINTS; ++i)
		points[i] = getRoutePoint(base, enemyBase, bend, (Real)i / (NUM_GUIDE_POINTS - 1));

	const Int numCells = grid.getNumCells();
	guideCost.assign(numCells, 0);
	for (Int index = 0; index < numCells; ++index)
	{
		if (!grid.isOpen[index])
			continue;
		const Coord3D center = grid.getCenter(index);
		Real nearest = distanceToSegment(center, points[0], points[1]);
		for (Int i = 2; i < NUM_GUIDE_POINTS; ++i)
			nearest = std::min(nearest, distanceToSegment(center, points[i - 1], points[i]));
		guideCost[index] = (Int)(GUIDE_COST * std::min(nearest / width, GUIDE_COST_LIMIT));
	}
}

//-------------------------------------------------------------------------------------------------
/// The waypoints along the cells of the path, from the edge of the base on. Each straight line between
/// two of them is clear, so the units do not run into buildings or cliffs on the way.
static void makeRoutePoints(const Grid& grid, const LocomotorSet& locomotors, const std::vector<Int>& path,
	const Coord3D& base, Real startRadius, Coord3D points[NUM_ROUTE_POINTS])
{
	std::vector<Coord3D> cells;
	for (size_t i = 0; i < path.size(); ++i)
		cells.push_back(grid.getCenter(path[i]));
	const Int numCells = (Int)cells.size();

	Int start = 0;
	while (start < numCells - 2 && distance2D(cells[start], base) < startRadius)
		++start;
	Real length = 0.0f;
	for (Int i = start + 1; i < numCells; ++i)
		length += distance2D(cells[i - 1], cells[i]);

	// Greedy: each waypoint as far along as the line to it is clear and not too long.
	std::vector<Coord3D> corners;
	Real maxLeg = std::max(grid.cellSize, length / (NUM_ROUTE_POINTS - 1));
	for (Int attempt = 0; attempt < 8; ++attempt)
	{
		corners.clear();
		corners.push_back(cells[start]);
		Int anchor = start;
		while (anchor < numCells - 1)
		{
			Int next = anchor + 1;
			while (next + 1 < numCells && distance2D(cells[anchor], cells[next + 1]) <= maxLeg
				&& isClearLine(locomotors, cells[anchor], cells[next + 1]))
				++next;
			corners.push_back(cells[next]);
			anchor = next;
		}
		if ((Int)corners.size() <= NUM_ROUTE_POINTS)
			break;
		maxLeg *= 1.4f;
	}
	// Still too many: keep every so many of them.
	if ((Int)corners.size() > NUM_ROUTE_POINTS)
	{
		std::vector<Coord3D> kept;
		for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
			kept.push_back(corners[i * ((Int)corners.size() - 1) / (NUM_ROUTE_POINTS - 1)]);
		corners.swap(kept);
	}
	// Too few: split the longest lines, which are clear, in the middle.
	while ((Int)corners.size() < NUM_ROUTE_POINTS)
	{
		Int longest = 0;
		for (Int i = 1; i + 1 < (Int)corners.size(); ++i)
		{
			if (distance2D(corners[i], corners[i + 1]) > distance2D(corners[longest], corners[longest + 1]))
				longest = i;
		}
		Coord3D middle;
		middle.x = (corners[longest].x + corners[longest + 1].x) * 0.5f;
		middle.y = (corners[longest].y + corners[longest + 1].y) * 0.5f;
		middle.z = 0.0f;
		corners.insert(corners.begin() + longest + 1, middle);
	}

	for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
	{
		points[i] = corners[i];
		points[i].z = TheTerrainLogic->getGroundHeight(points[i].x, points[i].y);
	}
}

//-------------------------------------------------------------------------------------------------
/// Without a path on the grid: the guide, with each point moved to where the scout can go.
static void makeCurvePoints(Object* scout, const Coord3D& base, Real baseRadius, const Coord3D& enemyBase, Real bend,
	Coord3D points[NUM_ROUTE_POINTS])
{
	const Real dist = std::max(distance2D(base, enemyBase), 1.0f);
	const Real start = std::min(0.3f, (baseRadius + INNER_PERIMETER_EXTRA) / dist);
	for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
	{
		const Real t = start + (1.0f - start) * i / (NUM_ROUTE_POINTS - 1);
		points[i] = getRoutePoint(base, enemyBase, bend, t);
		moveToReachable(scout, points[i]);
	}
}

//-------------------------------------------------------------------------------------------------
static Bool hasPathLabel(const Waypoint& way, const AsciiString& label)
{
	return way.getPathLabel1() == label || way.getPathLabel2() == label || way.getPathLabel3() == label;
}

//-------------------------------------------------------------------------------------------------
static Bool isLinkedTo(const Waypoint& from, const Waypoint& to)
{
	for (Int i = 0; i < from.getNumLinks(); ++i)
	{
		if (from.getLink(i) == &to)
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// TheSuperHackers @feature AdrianeYves 26/12/2026 Path labels for the attack paths that the map maker made.
/// The points of the path of the map with the label Coop_Player_N_Center, _Flank or _Backdoor, from its end
/// nearest to the base on, whichever way it was drawn. Returns FALSE if the map has no such path.
static Bool findMapRoute(Int sideIndex, Int route, const Coord3D& base, std::vector<Coord3D>& corners)
{
	AsciiString label;
	label.format("Coop_Player_%d_%s", sideIndex + 1, ROUTE_NAMES[route]);
	std::vector<const Waypoint*> ways;
	for (const Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
	{
		if (hasPathLabel(*way, label))
			ways.push_back(way);
	}

	const Int numWays = (Int)ways.size();
	Int current = -1;
	for (Int i = 0; i < numWays; ++i)
	{
		Int numNeighbors = 0;
		for (Int k = 0; k < numWays; ++k)
		{
			if (k != i && (isLinkedTo(*ways[i], *ways[k]) || isLinkedTo(*ways[k], *ways[i])))
				++numNeighbors;
		}
		if (numNeighbors == 1 && (current < 0
			|| distance2D(*ways[i]->getLocation(), base) < distance2D(*ways[current]->getLocation(), base)))
			current = i;
	}

	corners.clear();
	std::vector<UnsignedByte> isUsed(numWays, 0);
	while (current >= 0)
	{
		isUsed[current] = 1;
		corners.push_back(*ways[current]->getLocation());
		Int next = -1;
		for (Int k = 0; k < numWays && next < 0; ++k)
		{
			if (!isUsed[k] && (isLinkedTo(*ways[current], *ways[k]) || isLinkedTo(*ways[k], *ways[current])))
				next = k;
		}
		current = next;
	}
	return corners.size() >= 2;
}

//-------------------------------------------------------------------------------------------------
/// The waypoints for a path of the map. All of its own points are kept if there are not too many. Else those
/// that bend it the least are left out.
static void makeMapRoutePoints(Object* scout, std::vector<Coord3D> corners, Coord3D points[NUM_ROUTE_POINTS])
{
	while ((Int)corners.size() > NUM_ROUTE_POINTS)
	{
		Int straightest = 1;
		Real leastDetour = 0.0f;
		for (Int i = 1; i + 1 < (Int)corners.size(); ++i)
		{
			const Real detour = distance2D(corners[i - 1], corners[i]) + distance2D(corners[i], corners[i + 1])
				- distance2D(corners[i - 1], corners[i + 1]);
			if (i == 1 || detour < leastDetour)
			{
				straightest = i;
				leastDetour = detour;
			}
		}
		corners.erase(corners.begin() + straightest);
	}
	while ((Int)corners.size() < NUM_ROUTE_POINTS)
	{
		Int longest = 0;
		for (Int i = 1; i + 1 < (Int)corners.size(); ++i)
		{
			if (distance2D(corners[i], corners[i + 1]) > distance2D(corners[longest], corners[longest + 1]))
				longest = i;
		}
		Coord3D middle;
		middle.x = (corners[longest].x + corners[longest + 1].x) * 0.5f;
		middle.y = (corners[longest].y + corners[longest + 1].y) * 0.5f;
		middle.z = 0.0f;
		moveToReachable(scout, middle);
		corners.insert(corners.begin() + longest + 1, middle);
	}
	for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
	{
		points[i] = corners[i];
		points[i].z = TheTerrainLogic->getGroundHeight(points[i].x, points[i].y);
	}
}

//-------------------------------------------------------------------------------------------------
/// The cells of the grid that the lines between the points cross.
static void getCellsAlong(const Grid& grid, const Coord3D points[NUM_ROUTE_POINTS], std::vector<Int>& path)
{
	path.clear();
	for (Int i = 1; i < NUM_ROUTE_POINTS; ++i)
	{
		const Int numSteps = std::max(1, (Int)(distance2D(points[i - 1], points[i]) / (grid.cellSize * 0.5f)));
		for (Int step = 0; step <= numSteps; ++step)
		{
			const Real t = (Real)step / numSteps;
			Coord3D pos;
			pos.x = points[i - 1].x + (points[i].x - points[i - 1].x) * t;
			pos.y = points[i - 1].y + (points[i].y - points[i - 1].y) * t;
			pos.z = 0.0f;
			const Int cell = grid.getCellAt(pos);
			if (path.empty() || path.back() != cell)
				path.push_back(cell);
		}
	}
}

//-------------------------------------------------------------------------------------------------
static void placeRoutes(RouteBlock& block, Int sideIndex, Object* scout, const Coord3D& base, Real baseRadius, const Coord3D& enemyBase,
	Real enemyRadius)
{
	const LocomotorSet& locomotors = scout->getAIUpdateInterface()->getLocomotorSet();
	Grid grid;
	buildGrid(grid, locomotors);
	const Int start = findOpenCell(grid, base);
	const Int goalCell = findOpenCell(grid, enemyBase);
	const Coord3D goal = goalCell >= 0 ? grid.getCenter(goalCell) : enemyBase;
	const Real dist = distance2D(base, enemyBase);
	const Real spacing = std::clamp(dist * PATH_SPACING_PART, MIN_PATH_SPACING, MAX_PATH_SPACING);
	const Real guideWidth = std::max(MIN_GUIDE_WIDTH, dist * GUIDE_WIDTH_PART);
	Real bends[ROUTE_COUNT];
	chooseBends(grid, base, enemyBase, bends);

	// The paths start at the edge of the base, so that the skirmish AI can tell from the first point
	// which way the base defenses must face.
	const Int numCells = grid.getNumCells();
	std::vector<Int> pathCost(numCells, 0);
	Real centerLength = 0.0f;

	// The paths that the map has for this ally come first, so that the others keep away from them.
	Bool isMapRoute[ROUTE_COUNT];
	for (Int route = 0; route < ROUTE_COUNT; ++route)
	{
		std::vector<Coord3D> corners;
		isMapRoute[route] = findMapRoute(sideIndex, route, base, corners);
		if (!isMapRoute[route])
			continue;
		Coord3D points[NUM_ROUTE_POINTS];
		makeMapRoutePoints(scout, corners, points);
		std::vector<Int> path;
		getCellsAlong(grid, points, path);
		if (route == ROUTE_CENTER)
			centerLength = getPathLength(grid, path);
		addPathCost(grid, path, spacing, base, baseRadius, enemyBase, enemyRadius, pathCost);
		for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
			block.points[route][i]->setLocation(points[i]);
	}

	for (Int route = 0; route < ROUTE_COUNT; ++route)
	{
		if (isMapRoute[route])
			continue;

		std::vector<Int> guideCost;
		computeGuideCost(grid, base, enemyBase, bends[route], guideWidth, guideCost);

		// A path that goes far around follows its guide less, so that it does not get too long.
		static const Real GUIDE_WEIGHTS[] = { 1.0f, 0.5f, 0.25f };
		std::vector<Int> path;
		Bool hasPath = FALSE;
		for (Int attempt = 0; attempt < (Int)ARRAY_SIZE(GUIDE_WEIGHTS) && start >= 0; ++attempt)
		{
			std::vector<Int> extraCost(numCells);
			for (Int index = 0; index < numCells; ++index)
				extraCost[index] = pathCost[index] + (Int)(guideCost[index] * GUIDE_WEIGHTS[attempt]);
			std::vector<Int> attemptPath;
			if (!findGridPath(grid, start, goal, GOAL_RADIUS, extraCost, attemptPath) || attemptPath.size() < 2)
				break;
			path.swap(attemptPath);
			hasPath = TRUE;
			if (route == ROUTE_CENTER || getPathLength(grid, path) <= MAX_DETOUR * centerLength)
				break;
		}

		Coord3D points[NUM_ROUTE_POINTS];
		if (hasPath)
		{
			if (route == ROUTE_CENTER)
				centerLength = getPathLength(grid, path);
			makeRoutePoints(grid, locomotors, path, base, baseRadius + INNER_PERIMETER_EXTRA, points);
			addPathCost(grid, path, spacing, base, baseRadius, enemyBase, enemyRadius, pathCost);
		}
		else
		{
			makeCurvePoints(scout, base, baseRadius, enemyBase, bends[route], points);
		}
		for (Int i = 0; i < NUM_ROUTE_POINTS; ++i)
			block.points[route][i]->setLocation(points[i]);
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

	placeRoutes(*block, sideIndex, scout, base, baseRadius, enemyBase, enemyRadius);

	const Real dist = distance2D(base, enemyBase);
	placeArea(field, sideIndex, AREA_MY_INNER_PERIMETER, base, baseRadius + INNER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_MY_OUTER_PERIMETER, base, baseRadius + OUTER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_ENEMY_INNER_PERIMETER, enemyBase, enemyRadius + INNER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_ENEMY_OUTER_PERIMETER, enemyBase, enemyRadius + OUTER_PERIMETER_EXTRA);
	placeArea(field, sideIndex, AREA_COMBAT_ZONE, *block->points[ROUTE_CENTER][NUM_ROUTE_POINTS / 2]->getLocation(),
		std::clamp(dist * 0.2f, 250.0f, 700.0f));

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
