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

// CoopAllyBuild.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 24/12/2026 Building placement of coop computer players.

#include "GameLogic/CoopAllyBuild.h"

#include <map>

#include "Common/BuildAssistant.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/TerrainVisual.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/CoopAllyAI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"

namespace CoopAllyBuild
{

static const Real RING_STEP = 2 * PATHFIND_CELL_SIZE_F;	///< the rings of spots around the build list position
static const Int NUM_RINGS = 75;										///< so up to 1500 away
static const Real RING_SPOT_PART = 0.12f;						///< spots on a ring are this part of its radius apart, at least RING_STEP
static const Real MAP_EDGE_MARGIN = 30.0f;
static const UnsignedInt WAIT_FRAMES = 5 * LOGICFRAMES_PER_SECOND;

static const UnsignedInt LEGAL_OPTIONS = BuildAssistant::CLEAR_PATH | BuildAssistant::TERRAIN_RESTRICTIONS
	| BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::NO_ENEMY_OBJECT_OVERLAP;

typedef std::map<const BuildListInfo*, UnsignedInt> WaitMap;	///< build list entry, frame until it waits
static WaitMap s_waits;

//-------------------------------------------------------------------------------------------------
Bool isAllyPlayer(const Player& player)
{
	return CoopAllyAI::isAllySide(TheNameKeyGenerator->keyToName(player.getPlayerNameKey()));
}

//-------------------------------------------------------------------------------------------------
void reset()
{
	s_waits.clear();
}

//-------------------------------------------------------------------------------------------------
Bool isWaiting(const BuildListInfo& info)
{
	WaitMap::const_iterator it = s_waits.find(&info);
	return it != s_waits.end() && TheGameLogic->getFrame() < it->second;
}

//-------------------------------------------------------------------------------------------------
static Bool canBuildAt(const ThingTemplate& building, Object& dozer, Player& player, const Coord3D& pos, Real angle)
{
	const Bool isLegal = TheBuildAssistant->isLocationLegalToBuild(&pos, &building, angle, LEGAL_OPTIONS, &dozer, &player) == LBC_OK;
	TheTerrainVisual->removeAllBibs();	// isLocationLegalToBuild adds bib feedback, turn it off.
	if (!isLegal)
		return FALSE;
	// Not on land that the dozer cannot get to, like across water.
	AIUpdateInterface* ai = dozer.getAIUpdateInterface();
	return !ai || TheAI->pathfinder()->clientSafeQuickDoesPathExist(ai->getLocomotorSet(), dozer.getPosition(), &pos);
}

//-------------------------------------------------------------------------------------------------
Bool findBuildPosition(const ThingTemplate& building, BuildListInfo& info, Object& dozer, Player& player, Coord3D& pos,
	Real& angle)
{
	// A long building also tries the other way round.
	const GeometryInfo& geometry = building.getTemplateGeometryInfo();
	const Bool isLong = fabs(geometry.getMajorRadius() - geometry.getMinorRadius()) > PATHFIND_CELL_SIZE_F;
	const Real angles[2] = { angle, angle + PI / 2 };
	const Int numAngles = isLong ? 2 : 1;

	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Coord3D hint = pos;
	for (Int ring = 0; ring <= NUM_RINGS; ++ring)
	{
		const Real radius = ring * RING_STEP;
		const Int numSpots = ring == 0 ? 1 : std::max(6, (Int)(2 * PI * radius / std::max(RING_STEP, radius * RING_SPOT_PART)));
		for (Int spot = 0; spot < numSpots; ++spot)
		{
			// Each ring starts at another angle, so that the spots of the rings do not line up.
			const Real spotAngle = 2 * PI * (spot + 0.5f * (ring & 1)) / numSpots;
			Coord3D test;
			test.x = std::clamp(hint.x + radius * Cos(spotAngle), extent.lo.x + MAP_EDGE_MARGIN, extent.hi.x - MAP_EDGE_MARGIN);
			test.y = std::clamp(hint.y + radius * Sin(spotAngle), extent.lo.y + MAP_EDGE_MARGIN, extent.hi.y - MAP_EDGE_MARGIN);
			test.z = TheTerrainLogic->getGroundHeight(test.x, test.y);
			for (Int i = 0; i < numAngles; ++i)
			{
				if (!canBuildAt(building, dozer, player, test, angles[i]))
					continue;
				pos = test;
				angle = angles[i];
				if (ring > 0 || i > 0)
				{
					// Rebuilds go where it worked.
					Coord3D location = test;
					location.z = 0.0f;
					info.setLocation(location);
					info.setAngle(angles[i]);
				}
				s_waits.erase(&info);
				return TRUE;
			}
		}
	}

	DEBUG_LOG(("CoopAllyBuild - no room for %s near (%.0f, %.0f)", building.getName().str(), hint.x, hint.y));
	s_waits[&info] = TheGameLogic->getFrame() + WAIT_FRAMES;
	return FALSE;
}

}

#endif // ENABLE_COOP_CAMPAIGN
