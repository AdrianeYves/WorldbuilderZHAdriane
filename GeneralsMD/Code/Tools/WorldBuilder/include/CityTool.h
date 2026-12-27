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

// CityTool.h
// Drag a box in the view, then the City Options panel fills it with roads, sidewalks, buildings and
// props. What the tool made is listed in CityToolObjects.txt in the map folder, so Regenerate and
// Clear only delete those objects.

#pragma once

#ifndef CityTool_H
#define CityTool_H

#include "Tool.h"
#include "Common/AsciiString.h"

class CWorldBuilderDoc;

/// Road layouts of the city tool.
enum
{
	CITY_GRID,				///< straight streets that cross the whole box
	CITY_IRREGULAR,		///< streets that bend 45 degrees, fork in a Y or leave each other at an angle, uneven blocks
	CITY_LINEAR,			///< one main street along the long side, side streets coming off it
	CITY_SUPERBLOCKS,	///< blocks shaped like game pieces (T, L, squares, bars) that fill the whole box
	CITY_RADIAL,			///< a plaza in the middle, rings of blocks around it, main streets out to the box
	CITY_METROPOLIS,	///< a double main road through the middle, another one across it, a grid in each quarter
	CITY_RING					///< a main road around the center, a grid inside, roads out to the sides and corners of the box
};

/// Everything the panel sets for one generate.
struct CitySettings
{
	Int layout;
	AsciiString road;				///< secondary streets
	AsciiString mainRoad;		///< main streets, empty: the same as road
	Int mainEvery;					///< every how many streets one is a main street, 0: none
	AsciiString alleyRoad;	///< alleys through the blocks, empty: none
	AsciiString parkingRoad;	///< lines of the parking blocks, empty: none
	Int alleys;							///< percent of the blocks with an alley
	Int parking;						///< percent of the blocks that are parking
	Int sidewalkGaps;				///< percent of the block sides without sidewalk
	Int landmarks;					///< percent of the blocks a landmark fits in that get one
	Int walls;							///< percent of the blocks with a wall around them
	AsciiString rings;			///< Radial: width of each ring stage from the middle out, "250, 150"; empty: block depth
	AsciiString sidewalk;		///< empty: no sidewalk
	Int corner;							///< 0 broad curve, 1 tight curve, 2 angled
	Real blockWidth;
	Real blockDepth;
	Int variation;					///< percent
	Bool edgeRoad;					///< a road around the box
	Int buildingFill;				///< percent of the lots that get a building
	Real buildingGap;
	Bool flatten;
	Int trash;							///< props density, percent
	Int bushes;
	Int lights;
	Int cars;
	Int streetProps;
	UnsignedInt seed;
};

class CityTool : public Tool
{
public:
	CityTool(void);
	~CityTool(void);

	virtual void activate();
	virtual void deactivate();
	virtual void mouseDown(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);
	virtual void mouseMoved(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);
	virtual void mouseUp(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);

	/// The box to draw in the 3D view, while the tool is selected.
	static Bool getBox(Real *x0, Real *y0, Real *x1, Real *y1);

	/// Fill the box. Regenerate first deletes what the tool made in the box.
	static void generate(Bool regenerate);
	/// Delete what the tool made in the box.
	static void clear(void);

protected:
	static Bool m_active;
	static Bool m_haveBox;
	static Real m_boxX0, m_boxY0, m_boxX1, m_boxY1;
	static CWorldBuilderDoc *m_boxDoc;

	Bool m_dragging;
	Coord3D m_dragStart;

	void setBox(const Coord3D &a, const Coord3D &b, CWorldBuilderDoc *pDoc);
	static Bool checkBox(CWorldBuilderDoc *pDoc);
	static void run(Bool deleteOld, Bool makeNew);
};

#endif
