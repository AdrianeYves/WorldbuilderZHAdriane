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

// CityTool.cpp
// Fills a box with a town: roads, sidewalks, buildings and props from a city set.
//
// The town is made of blocks, each a polygon whose sides know which road runs along them.
// The roads are taken from the block sides afterwards, cut where other streets meet them, so
// T junctions line up by themselves. Alleys, parking lines and landmarks go inside the blocks.

#include "StdAfx.h"
#include "resource.h"

#include "CityTool.h"
#include "CityOptions.h"
#include "CUndoable.h"
#include "DrawObject.h"
#include "MainFrm.h"
#include "PointerTool.h"
#include "WbView.h"
#include "WHeightMapEdit.h"
#include "WorldBuilderDoc.h"
#include "Common/Geometry.h"
#include "Common/MapObject.h"
#include "Common/ThingTemplate.h"
#include "Common/WellKnownKeys.h"
#include "GameClient/TerrainRoads.h"
#include "W3DDevice/GameClient/HeightMap.h"

#include <algorithm>
#include <vector>

Bool localIsUnderwater(Real x, Real y);	// GroveTool.cpp

#define CITY_OBJECTS_FILE "CityToolObjects.txt"
#define MAX_OBJECTS_WITHOUT_ASKING 4000

Bool CityTool::m_active = false;
Bool CityTool::m_haveBox = false;
Real CityTool::m_boxX0 = 0;
Real CityTool::m_boxY0 = 0;
Real CityTool::m_boxX1 = 0;
Real CityTool::m_boxY1 = 0;
CWorldBuilderDoc *CityTool::m_boxDoc = NULL;

//-------------------------------------------------------------------------------------------------
// What the tool made: name and spot of each object, kept in the map folder.
//-------------------------------------------------------------------------------------------------

struct CityEntry
{
	AsciiString name;
	Real x, y;
};

static std::vector<CityEntry> s_entries;
static AsciiString s_entriesPath;
static Bool s_entriesStarted = false;

static Bool isEntryOf(const CityEntry &e, MapObject *obj)
{
	const Coord3D *loc = obj->getLocation();
	return fabs(loc->x - e.x) < 0.6f && fabs(loc->y - e.y) < 0.6f && obj->getName().compareNoCase(e.name) == 0;
}

static Bool isMadeByTool(MapObject *obj)
{
	for (size_t i = 0; i < s_entries.size(); i++) {
		if (isEntryOf(s_entries[i], obj)) return true;
	}
	return false;
}

/// Keeps only the entries of objects that are on the map.
static void pruneEntries(std::vector<CityEntry> &entries)
{
	std::vector<CityEntry> kept;
	for (size_t i = 0; i < entries.size(); i++) {
		for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
			if (isEntryOf(entries[i], obj)) {
				kept.push_back(entries[i]);
				break;
			}
		}
	}
	entries.swap(kept);
}

static AsciiString entriesFile(CWorldBuilderDoc *pDoc)
{
	CString path = pDoc->GetPathName();
	Int slash = path.ReverseFind('\\');
	if (slash < 0) slash = path.ReverseFind('/');
	AsciiString out;
	if (slash >= 0) {
		out.format("%s%s", (LPCSTR)path.Left(slash + 1), CITY_OBJECTS_FILE);
	}
	return out;
}

/// The list follows the map: when another map is opened (or this one saved somewhere else), the
/// entries of objects that are still here are kept and the new folder's list is added.
static void loadEntries(CWorldBuilderDoc *pDoc)
{
	AsciiString path = entriesFile(pDoc);
	if (s_entriesStarted && path == s_entriesPath) return;
	s_entriesStarted = true;
	s_entriesPath = path;
	pruneEntries(s_entries);
	if (path.isEmpty()) return;

	FILE *fp = fopen(path.str(), "r");
	if (!fp) return;
	std::vector<CityEntry> loaded;
	char line[512];
	while (fgets(line, sizeof(line), fp)) {
		if (line[0] == ';') continue;
		float x, y;
		char name[256];
		if (sscanf(line, "%f %f %255s", &x, &y, name) == 3) {
			CityEntry e;
			e.name = name;
			e.x = x;
			e.y = y;
			loaded.push_back(e);
		}
	}
	fclose(fp);
	pruneEntries(loaded);
	s_entries.insert(s_entries.end(), loaded.begin(), loaded.end());
}

static void saveEntries(void)
{
	if (s_entriesPath.isEmpty()) return;
	FILE *fp = fopen(s_entriesPath.str(), "w");
	if (!fp) return;
	fprintf(fp, "; Objects made by the WorldBuilder City tool: x y name. Regenerate and Clear only delete these.\n");
	for (size_t i = 0; i < s_entries.size(); i++) {
		fprintf(fp, "%.2f %.2f %s\n", s_entries[i].x, s_entries[i].y, s_entries[i].name.str());
	}
	fclose(fp);
}

//-------------------------------------------------------------------------------------------------
// Helpers
//-------------------------------------------------------------------------------------------------

/// Own random numbers, so the same seed and settings give the same town.
class CityRandom
{
	UnsignedInt m_state;
public:
	CityRandom(UnsignedInt seed) : m_state(seed * 2654435761u + 12345u) {}
	UnsignedInt next(void)
	{
		m_state = m_state * 1103515245u + 12345u;
		return (m_state >> 8) & 0xFFFFFF;
	}
	Real real(Real lo, Real hi) { return lo + (hi - lo) * ((Real)next() / 16777216.0f); }
	Int range(Int lo, Int hi) { return lo + (Int)(next() % (UnsignedInt)(hi - lo + 1)); }
	Bool chance(Int percent) { return range(0, 99) < percent; }
};

/// A turned rectangle on the ground.
struct CityBox
{
	Real cx, cy;		///< center
	Real ax, ay;		///< direction of the object's x
	Real hx, hy;		///< half sizes along its x and y
	Real reach;			///< distance from the center to a corner
};

static CityBox makeBox(Real cx, Real cy, Real angle, Real hx, Real hy)
{
	CityBox b;
	b.cx = cx;
	b.cy = cy;
	b.ax = (Real)cos(angle);
	b.ay = (Real)sin(angle);
	b.hx = hx;
	b.hy = hy;
	b.reach = (Real)sqrt(hx*hx + hy*hy);
	return b;
}

/// Half size of the box measured along the direction (vx, vy).
static Real boxExtent(const CityBox &b, Real vx, Real vy)
{
	return b.hx * (Real)fabs(b.ax*vx + b.ay*vy) + b.hy * (Real)fabs(-b.ay*vx + b.ax*vy);
}

static Bool boxesOverlap(const CityBox &a, const CityBox &b, Real margin)
{
	Real dx = b.cx - a.cx;
	Real dy = b.cy - a.cy;
	Real reach = a.reach + b.reach + margin;
	if (dx*dx + dy*dy > reach*reach) return false;
	const Real axes[4][2] = { {a.ax, a.ay}, {-a.ay, a.ax}, {b.ax, b.ay}, {-b.ay, b.ax} };
	for (Int i = 0; i < 4; i++) {
		Real nx = axes[i][0], ny = axes[i][1];
		if ((Real)fabs(dx*nx + dy*ny) > boxExtent(a, nx, ny) + boxExtent(b, nx, ny) + margin) return false;
	}
	return true;
}

static Bool pointInBox(const CityBox &b, Real x, Real y, Real margin)
{
	Real dx = x - b.cx, dy = y - b.cy;
	return (Real)fabs(dx*b.ax + dy*b.ay) <= b.hx + margin && (Real)fabs(-dx*b.ay + dy*b.ax) <= b.hy + margin;
}

static void boxCorners(const CityBox &b, Real xs[4], Real ys[4])
{
	const Real sx[4] = { 1, -1, -1, 1 };
	const Real sy[4] = { 1, 1, -1, -1 };
	for (Int i = 0; i < 4; i++) {
		xs[i] = b.cx + b.ax*b.hx*sx[i] - b.ay*b.hy*sy[i];
		ys[i] = b.cy + b.ay*b.hx*sx[i] + b.ax*b.hy*sy[i];
	}
}

/// Half sizes of an object, from its footprint in the game.
static void thingSize(const ThingTemplate *tt, Real *hx, Real *hy)
{
	const GeometryInfo &geom = tt->getTemplateGeometryInfo();
	*hx = geom.getMajorRadius();
	*hy = (geom.getGeomType() == GEOMETRY_BOX) ? geom.getMinorRadius() : geom.getMajorRadius();
	if (*hx < 2.0f) *hx = 2.0f;
	if (*hy < 2.0f) *hy = 2.0f;
}

static Bool groundIsFree(Real x, Real y)
{
	if (localIsUnderwater(x, y)) return false;
	if (TheTerrainRenderObject && TheTerrainRenderObject->isCliffCell(x, y)) return false;
	return true;
}

//-------------------------------------------------------------------------------------------------
// Polygons
//-------------------------------------------------------------------------------------------------

/// Road classes of a block side.
enum { ROAD_NONE = 0, ROAD_SECONDARY = 1, ROAD_MAIN = 2, ROAD_CLASSES = 3 };

struct CityPt
{
	Real x, y;
};

static CityPt makePt(Real x, Real y)
{
	CityPt p;
	p.x = x;
	p.y = y;
	return p;
}

/// A road piece between two street corners.
struct CitySeg
{
	Int a, b, cls;
	Bool curve;	///< a piece of a ring road: no corner type, so the ring stays round
};

/// A block: convex, counterclockwise. road[i] is the road along p[i] -> p[i+1].
struct CityPoly
{
	std::vector<CityPt> p;
	std::vector<Int> road;
	std::vector<Bool> curve;	///< per side: part of a ring road (empty: none)
	Bool plaza;								///< the park in the middle of the Radial layout
	Bool median;							///< the strip between the halves of a Metropolis double road
	CityPoly() : plaza(false), median(false) {}
	Bool curved(Int i) const { return i < (Int)curve.size() && curve[i]; }
};

static Real cross3(const CityPt &o, const CityPt &a, const CityPt &b)
{
	return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

static Real distance(const CityPt &a, const CityPt &b)
{
	return (Real)sqrt((a.x - b.x)*(a.x - b.x) + (a.y - b.y)*(a.y - b.y));
}

static Real polyArea(const std::vector<CityPt> &p)
{
	Real area = 0;
	for (size_t i = 0; i < p.size(); i++) {
		const CityPt &a = p[i];
		const CityPt &b = p[(i + 1) % p.size()];
		area += a.x * b.y - b.x * a.y;
	}
	return area / 2;
}

/// Every corner turns left (a straight one is allowed). Sides of no length are skipped.
static Bool isConvex(const std::vector<CityPt> &pts)
{
	std::vector<CityPt> p;
	for (size_t k = 0; k < pts.size(); k++) {
		if (p.empty() || distance(p.back(), pts[k]) > 0.05f) p.push_back(pts[k]);
	}
	while (p.size() > 1 && distance(p.back(), p.front()) <= 0.05f) p.pop_back();
	Int n = (Int)p.size();
	if (n < 3) return false;
	for (Int i = 0; i < n; i++) {
		const CityPt &a = p[(i + n - 1) % n];
		const CityPt &b = p[i];
		const CityPt &c = p[(i + 1) % n];
		Real len = distance(a, b) * distance(b, c);
		if (cross3(a, b, c) / len < -0.02f) return false;
	}
	return true;
}

/// Inside the polygon (any shape), or no farther than tol from its edge.
static Bool insidePoly(const std::vector<CityPt> &p, Real x, Real y, Real tol)
{
	Bool in = false;
	Real nearest = 1e9f;
	const size_t n = p.size();
	for (size_t i = 0, j = n - 1; i < n; j = i++) {
		const CityPt &a = p[i];
		const CityPt &b = p[j];
		if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) in = !in;
		Real dx = b.x - a.x, dy = b.y - a.y, len2 = dx*dx + dy*dy;
		Real t = len2 > 0.0001f ? ((x - a.x) * dx + (y - a.y) * dy) / len2 : 0;
		if (t < 0) t = 0;
		if (t > 1) t = 1;
		Real ex = a.x + dx*t - x, ey = a.y + dy*t - y;
		nearest = min(nearest, (Real)sqrt(ex*ex + ey*ey));
	}
	return in || nearest <= tol;
}

/// A corner of the polygon inside the box: the inner corner of an L or T block poking into it.
static Bool polyCornerInBox(const CityBox &b, const std::vector<CityPt> &p)
{
	for (size_t i = 0; i < p.size(); i++) {
		if (pointInBox(b, p[i].x, p[i].y, -1.0f)) return true;
	}
	return false;
}

/// A rectangle along the map axes, its sides in order: south, east, north, west.
static Bool isRectangle(const std::vector<CityPt> &p)
{
	return p.size() == 4 && (Real)fabs(p[0].y - p[1].y) < 0.1f && (Real)fabs(p[1].x - p[2].x) < 0.1f
		&& (Real)fabs(p[2].y - p[3].y) < 0.1f && (Real)fabs(p[3].x - p[0].x) < 0.1f && p[2].x > p[0].x && p[2].y > p[0].y;
}

/// Where the lines p1 + t*d1 and p2 + s*d2 meet.
static Bool lineMeet(const CityPt &p1, Real d1x, Real d1y, const CityPt &p2, Real d2x, Real d2y, CityPt *out)
{
	Real den = d1x * d2y - d1y * d2x;
	if ((Real)fabs(den) < 1e-4f) return false;
	Real t = ((p2.x - p1.x) * d2y - (p2.y - p1.y) * d2x) / den;
	out->x = p1.x + d1x * t;
	out->y = p1.y + d1y * t;
	return true;
}

/// Side i of a polygon: start, unit direction, length. The inside is on the left.
static void polySide(const std::vector<CityPt> &p, Int i, CityPt *a, Real *dx, Real *dy, Real *len)
{
	const CityPt &s = p[i];
	const CityPt &e = p[(i + 1) % p.size()];
	*a = s;
	*len = distance(s, e);
	*dx = (*len > 0.001f) ? (e.x - s.x) / *len : 1.0f;
	*dy = (*len > 0.001f) ? (e.y - s.y) / *len : 0.0f;
}

/// The part of side i moved inside by off[i], within all the other sides moved inside by their off.
/// In a convex block every side limits it, so a short side between two streets that meet just past
/// it can't let the line run on across the other street. In an L or T block only the neighbour
/// sides do, which also turns the inner corner.
static Bool insetSide(const std::vector<CityPt> &p, Int i, const Real *off, CityPt *outA, CityPt *outB)
{
	Int n = (Int)p.size();
	Int prev = (i + n - 1) % n, next = (i + 1) % n;
	CityPt a;
	Real dx, dy, len;
	polySide(p, i, &a, &dx, &dy, &len);
	CityPt li = makePt(a.x - dy * off[i], a.y + dx * off[i]);
	if (len < 0.01f) return false;
	if (!isConvex(p)) {
		CityPt ap, an;
		Real pdx, pdy, plen, ndx, ndy, nlen;
		polySide(p, prev, &ap, &pdx, &pdy, &plen);
		polySide(p, next, &an, &ndx, &ndy, &nlen);
		CityPt lp = makePt(ap.x - pdy * off[prev], ap.y + pdx * off[prev]);
		CityPt ln = makePt(an.x - ndy * off[next], an.y + ndx * off[next]);
		// A neighbour going on straight: the side just ends there.
		if (!lineMeet(lp, pdx, pdy, li, dx, dy, outA)) *outA = li;
		if (!lineMeet(li, dx, dy, ln, ndx, ndy, outB)) *outB = makePt(li.x + dx * len, li.y + dy * len);
		return (outB->x - outA->x) * dx + (outB->y - outA->y) * dy > 1.0f;
	}
	// li + d*t, for t0 <= t <= t1.
	Real t0 = -1e9f, t1 = 1e9f;
	for (Int j = 0; j < n; j++) {
		if (j == i) continue;
		CityPt aj;
		Real jdx, jdy, jlen;
		polySide(p, j, &aj, &jdx, &jdy, &jlen);
		if (jlen < 0.01f) continue;
		CityPt lj = makePt(aj.x - jdy * off[j], aj.y + jdx * off[j]);
		Real c0 = jdx * (li.y - lj.y) - jdy * (li.x - lj.x);	// inside side j moved in: c0 + t*c1 >= 0
		Real c1 = jdx * dy - jdy * dx;
		if ((Real)fabs(c1) < 1e-3f) {
			if (jdx * dx + jdy * dy > 0) {
				// Going on straight (a corner of a joined block): the side ends at their corner.
				if (j == next) t1 = min(t1, len);
				if (j == prev) t0 = max(t0, 0.0f);
			} else if (c0 < -0.05f) {
				return false;	// the opposite side moved in past this one
			}
		} else if (c1 > 0) {
			t0 = max(t0, -c0 / c1);
		} else {
			t1 = min(t1, -c0 / c1);
		}
	}
	if (t0 < -1e8f || t1 > 1e8f) return false;
	*outA = makePt(li.x + dx * t0, li.y + dy * t0);
	*outB = makePt(li.x + dx * t1, li.y + dy * t1);
	return t1 - t0 > 1.0f;
}

/// The polygon with every side moved inside by its off. False if nothing is left. In a convex
/// block a side can be squeezed out by the sides around it: it stays, with no length, so side k of
/// the result is still side k of the block.
static Bool insetPoly(const std::vector<CityPt> &p, const Real *off, std::vector<CityPt> *out)
{
	Int n = (Int)p.size();
	out->clear();
	Bool convex = isConvex(p);
	std::vector<CityPt> starts(n), ends(n);
	std::vector<Bool> ok(n);
	Int i, count = 0;
	for (i = 0; i < n; i++) {
		ok[i] = insetSide(p, i, off, &starts[i], &ends[i]);
		if (ok[i]) count++;
		else if (!convex) return false;
	}
	if (count < 3) return false;
	for (i = 0; i < n; i++) {
		if (ok[i]) {
			out->push_back(starts[i]);
		} else {
			Int j = i;
			do { j = (j + n - 1) % n; } while (!ok[j]);
			out->push_back(ends[j]);
		}
	}
	if (polyArea(*out) <= 50.0f) return false;
	return !convex || isConvex(*out);
}

//-------------------------------------------------------------------------------------------------
// The generator
//-------------------------------------------------------------------------------------------------

/// A junction, bend or box corner of the Irregular streets.
struct CityNode
{
	CityPt p;
	Real reach;		///< how far along the streets the junction is drawn
	Bool tee;			///< a T with nothing on its far side: a street from there makes it a crossing
};

/// New streets through a block of the Irregular layout. paths[0] goes from side to side; in a Y,
/// paths[1] is the second leg, from the fork to a side.
struct CityCut
{
	std::vector< std::vector<CityPt> > paths;
	std::vector<CityNode> nodes;
	Int cls;
};

class CityGenerator
{
public:
	CityGenerator(const CitySettings &settings, const CitySet *set, Real x0, Real y0, Real x1, Real y1) :
		m_s(settings), m_set(set), m_rnd(settings.seed),
		m_x0(x0), m_y0(y0), m_x1(x1), m_y1(y1),
		m_head(NULL), m_tail(NULL), m_numObjects(0), m_numBuildings(0), m_numRoadPieces(0), m_numProps(0), m_numLandmarks(0)
	{
	}

	~CityGenerator()
	{
		if (m_head) m_head->deleteInstance();	// deletes the whole list
	}

	Bool init(AsciiString *error);
	void addObstacles(void);
	void build(void);
	void flatten(CWorldBuilderDoc *pDoc, WorldHeightMapEdit *pMap);

	/// The new objects, for AddObjectUndoable, which then owns them.
	MapObject *takeObjects(void) { MapObject *head = m_head; m_head = m_tail = NULL; return head; }

	CitySettings m_s;
	const CitySet *m_set;
	CityRandom m_rnd;
	Real m_x0, m_y0, m_x1, m_y1;
	AsciiString m_roadName[ROAD_CLASSES];
	Real m_half[ROAD_CLASSES];		///< half the drawn width of each road class
	Real m_walkWidth;							///< drawn width of the sidewalk, 0 for none
	Real m_walkMid;								///< from the road's edge to the sidewalk's middle
	Real m_walkOuter;							///< from the road's edge to the sidewalk's outer edge
	Real m_alleyHalf;
	Real m_parkingHalf;
	MapObject *m_head, *m_tail;
	Int m_numObjects, m_numBuildings, m_numRoadPieces, m_numProps, m_numLandmarks;
	std::vector<CityPoly> m_blocks;
	std::vector<CityNode> m_nodes;	///< Irregular and Ring road: every junction and bend so far
	std::vector<CityBox> m_obstacles;
	std::vector<CityBox> m_buildings;
	std::vector<CityEntry> m_made;
	std::vector<Bool> m_usedLandmark;	///< per landmark of the set: already in this town

private:
	Bool inBox(Real x, Real y, Real tol) const { return x >= m_x0 - tol && x <= m_x1 + tol && y >= m_y0 - tol && y <= m_y1 + tol; }
	void link(MapObject *obj);
	MapObject *addRoad(const AsciiString &name, const CityPt &a, const CityPt &b, Bool corners, Int flags1 = 0, Int flags2 = 0);
	MapObject *addThing(const ThingTemplate *thing, Real x, Real y, Real angle);
	const CityItem *pick(const std::vector<CityItem> &list);
	Bool placeProp(const std::vector<CityItem> &list, Real x, Real y, Real angle, Bool randomAngle);
	void makeSplits(Real start, Real end, Real size, std::vector<Real> &out);
	Int lineClass(Int k, Int n) const;
	void makeGridBlocks(void);
	void makeLinearBlocks(void);
	void alignSplits(const std::vector<Real> &fixed, std::vector<Real> &moved);
	void makeMetropolisBlocks(void);
	void addMedian(Bool uIsX, Real u0, Real u1, Real mid, Real half, const std::vector<Real> &low, const std::vector<Real> &high, Int startCls, Int endCls);
	void makeIrregularBlocks(void);
	void cutBlocks(std::vector<CityPoly> &work, Int mains);
	void makeRingBlocks(void);
	Real junctionWidth(Int cls) const;
	Bool addNode(CityCut *cut, const CityPt &p, Real reach, Bool square);
	Bool addSideNode(CityCut *cut, const CityPoly &poly, Int side, const CityPt &dir, const CityPt &p, Real hx, Real hy);
	Bool finishPath(CityCut *cut, const CityPoly &poly, std::vector<CityPt> &path, Real hx, Real hy);
	Bool extendPath(CityCut *cut, const CityPoly &poly, std::vector<CityPt> &path, Real hx, Real hy, Real lo, Real hi, Real reach);
	Bool randomCut(const CityPoly &poly, Int shape, Int cls, CityCut *cut);
	Bool isRoomy(const CityPoly &poly) const;
	Real applyCut(const CityPoly &poly, const CityCut &cut, Real smallest, std::vector<CityPoly> *out);
	void makeSuperBlocks(void);
	void makeRadialBlocks(void);
	void clipBlock(CityPoly &poly, Real a, Real b, Real c, Int cls);
	void addRect(Real ax, Real ay, Real bx, Real by, Int south, Int east, Int north, Int west);
	void makeRoads(void);
	void doBlock(const CityPoly &b);
	void doMedian(const CityPoly &b);
	void doAlley(const CityPoly &b);
	void addAlleyPiece(const CityPt &a, const CityPt &b, Bool straight, Bool capEnd);
	void doParking(const std::vector<CityPt> &lot);
	Bool placeLandmark(const std::vector<CityPt> &lot);
	Bool doWall(const std::vector<CityPt> &lot, const CityPoly &b, std::vector<CityPt> *inner);
	void wallRun(const CityPt &a, Real dx, Real dy, Real t0, Real t1);
	void addPiece(const ThingTemplate *thing, Real x, Real y, Real angle);
	void doMarket(const std::vector<CityPt> &lot);
	void sideLine(const CityPoly &b, Int side, Real offset, Real neighbourExtra, CityPt *a, CityPt *e);
	void doCars(const CityPoly &b, Int side);
	void doLights(const CityPoly &b, Int side);
	void doBuildings(const std::vector<CityPt> &lot, const CityPoly &b, Int side);
};

static Bool findRoadHalf(const AsciiString &name, Real *half, Real *width, AsciiString *error)
{
	TerrainRoadType *road = TheTerrainRoads->findRoad(name);
	if (road == NULL) {
		error->format("'%s' is not a road type.", name.str());
		return false;
	}
	*width = road->getRoadWidth() * road->getRoadWidthInTexture();
	*half = *width / 2.0f;
	return true;
}

Bool CityGenerator::init(AsciiString *error)
{
	if (TheTerrainRoads == NULL) {
		*error = "The road types of the game are not loaded.";
		return false;
	}
	Real width;
	m_roadName[ROAD_NONE] = AsciiString::TheEmptyString;
	m_half[ROAD_NONE] = 0;
	m_roadName[ROAD_SECONDARY] = m_s.road;
	m_roadName[ROAD_MAIN] = m_s.mainRoad.isEmpty() ? m_s.road : m_s.mainRoad;
	for (Int c = ROAD_SECONDARY; c < ROAD_CLASSES; c++) {
		if (!findRoadHalf(m_roadName[c], &m_half[c], &width, error)) return false;
	}
	m_walkWidth = m_walkMid = m_walkOuter = m_alleyHalf = m_parkingHalf = 0;
	if (!m_s.sidewalk.isEmpty() && !findRoadHalf(m_s.sidewalk, &width, &m_walkWidth, error)) return false;
	if (m_walkWidth > 0) {
		// Touching the road, unless the set places its own sidewalk elsewhere.
		m_walkMid = m_walkWidth / 2;
		if (m_set && m_set->sidewalkOffset >= 0 && m_s.sidewalk.compareNoCase(m_set->sidewalk) == 0) m_walkMid = m_set->sidewalkOffset;
		m_walkOuter = m_walkMid + m_walkWidth / 2;
	}
	if (!m_s.alleyRoad.isEmpty() && !findRoadHalf(m_s.alleyRoad, &m_alleyHalf, &width, error)) return false;
	if (!m_s.parkingRoad.isEmpty() && !findRoadHalf(m_s.parkingRoad, &m_parkingHalf, &width, error)) return false;
	if (m_set == NULL) {
		*error = "Choose a city set.";
		return false;
	}
	if (m_x1 - m_x0 < 60 || m_y1 - m_y0 < 60) {
		*error = "The box is too small.";
		return false;
	}
	return true;
}

/// Objects in the box that stay (placed by hand, or made before and not deleted now) are kept clear of.
void CityGenerator::addObstacles(void)
{
	for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
		if (obj->isSelected() || obj->isWaypoint() || obj->getFlag(FLAG_ROAD_FLAGS) || obj->getFlag(FLAG_BRIDGE_FLAGS)) continue;
		const ThingTemplate *tt = obj->getThingTemplate();
		if (tt == NULL) continue;
		const Coord3D *loc = obj->getLocation();
		if (!inBox(loc->x, loc->y, 100)) continue;
		Real hx, hy;
		thingSize(tt, &hx, &hy);
		m_obstacles.push_back(makeBox(loc->x, loc->y, obj->getAngle(), hx, hy));
	}
}

void CityGenerator::link(MapObject *obj)
{
	if (m_tail) m_tail->setNextMap(obj);
	else m_head = obj;
	m_tail = obj;
	m_numObjects++;
	CityEntry e;
	e.name = obj->getName();
	e.x = obj->getLocation()->x;
	e.y = obj->getLocation()->y;
	m_made.push_back(e);
}

/// Adds a road piece; returns its first point (the second is its next). corners: use the corner
/// type of the panel. flags1/flags2: more flags on each end.
MapObject *CityGenerator::addRoad(const AsciiString &name, const CityPt &pa, const CityPt &pb, Bool corners, Int flags1, Int flags2)
{
	if (distance(pa, pb) < 1.0f) return NULL;
	Coord3D a, b;
	a.x = pa.x; a.y = pa.y; a.z = MAGIC_GROUND_Z;
	b.x = pb.x; b.y = pb.y; b.z = MAGIC_GROUND_Z;
	MapObject *p1 = newInstance(MapObject)(a, name, 0.0f, 0, NULL, NULL);
	MapObject *p2 = newInstance(MapObject)(b, name, 0.0f, 0, NULL, NULL);
	p1->setFlag(FLAG_ROAD_POINT1);
	p2->setFlag(FLAG_ROAD_POINT2);
	if (corners && m_s.corner == 1) {
		p1->setFlag(FLAG_ROAD_CORNER_TIGHT);
		p2->setFlag(FLAG_ROAD_CORNER_TIGHT);
	} else if (corners && m_s.corner == 2) {
		p1->setFlag(FLAG_ROAD_CORNER_ANGLED);
		p2->setFlag(FLAG_ROAD_CORNER_ANGLED);
	}
	if (flags1) p1->setFlag(flags1);
	if (flags2) p2->setFlag(flags2);
	p1->setColor(RGB(255,255,0));	// road endpoints are yellow.
	p2->setColor(RGB(255,255,0));
	p1->getProperties()->setAsciiString(TheKey_originalOwner, NEUTRAL_TEAM_INTERNAL_STR);
	p2->getProperties()->setAsciiString(TheKey_originalOwner, NEUTRAL_TEAM_INTERNAL_STR);
	link(p1);
	link(p2);
	m_numRoadPieces++;
	return p1;
}

MapObject *CityGenerator::addThing(const ThingTemplate *thing, Real x, Real y, Real angle)
{
	Coord3D loc;
	loc.x = x;
	loc.y = y;
	loc.z = 0;
	MapObject *obj = newInstance(MapObject)(loc, thing->getName(), angle, 0, NULL, thing);
	obj->getProperties()->setAsciiString(TheKey_originalOwner, NEUTRAL_TEAM_INTERNAL_STR);
	link(obj);
	return obj;
}

const CityItem *CityGenerator::pick(const std::vector<CityItem> &list)
{
	if (list.empty()) return NULL;
	Int total = 0;
	for (size_t i = 0; i < list.size(); i++) total += list[i].weight;
	Int r = m_rnd.range(0, total - 1);
	for (size_t j = 0; j < list.size(); j++) {
		r -= list[j].weight;
		if (r < 0) return &list[j];
	}
	return &list.back();
}

Bool CityGenerator::placeProp(const std::vector<CityItem> &list, Real x, Real y, Real angle, Bool randomAngle)
{
	const CityItem *item = pick(list);
	if (item == NULL) return false;
	if (!inBox(x, y, 0)) return false;
	Real hx, hy;
	thingSize(item->thing, &hx, &hy);
	Real a = randomAngle ? m_rnd.real(0, 2*PI) : angle + item->angle;
	CityBox box = makeBox(x, y, a, hx, hy);
	for (size_t i = 0; i < m_obstacles.size(); i++) {
		if (boxesOverlap(box, m_obstacles[i], 1.0f)) return false;
	}
	if (!groundIsFree(x, y)) return false;
	addThing(item->thing, x, y, a);
	m_obstacles.push_back(box);
	m_numProps++;
	return true;
}

/// Cuts start..end into pieces about size long; variation makes them uneven.
void CityGenerator::makeSplits(Real start, Real end, Real size, std::vector<Real> &out)
{
	Real len = end - start;
	Int count = (Int)floor(len / size + 0.5f);
	if (count < 1) count = 1;
	std::vector<Real> widths;
	Real total = 0;
	for (Int i = 0; i < count; i++) {
		Real w = 1.0f + m_rnd.real(-1.0f, 1.0f) * m_s.variation * 0.006f;
		widths.push_back(w);
		total += w;
	}
	out.clear();
	out.push_back(start);
	Real at = start;
	for (Int j = 0; j < count - 1; j++) {
		at += widths[j] / total * len;
		out.push_back((Real)floor(at + 0.5f));
	}
	out.push_back(end);
}

/// Road class of street line k of 0..n: the outer ones are the edge road, every mainEvery-th one
/// counted from the middle is a main street.
Int CityGenerator::lineClass(Int k, Int n) const
{
	if (k == 0 || k == n) return m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;
	if (m_s.mainEvery > 0 && abs(k - n/2) % m_s.mainEvery == 0) return ROAD_MAIN;
	return ROAD_SECONDARY;
}

void CityGenerator::addRect(Real ax, Real ay, Real bx, Real by, Int south, Int east, Int north, Int west)
{
	CityPoly poly;
	Real x0 = min(ax, bx), x1 = max(ax, bx), y0 = min(ay, by), y1 = max(ay, by);
	poly.p.push_back(makePt(x0, y0));
	poly.p.push_back(makePt(x1, y0));
	poly.p.push_back(makePt(x1, y1));
	poly.p.push_back(makePt(x0, y1));
	poly.road.push_back(south);
	poly.road.push_back(east);
	poly.road.push_back(north);
	poly.road.push_back(west);
	m_blocks.push_back(poly);
}

/// Straight streets crossing the whole box; the block sizes vary with Variation.
void CityGenerator::makeGridBlocks(void)
{
	std::vector<Real> xs, ys;
	makeSplits(m_x0, m_x1, m_s.blockWidth, xs);
	makeSplits(m_y0, m_y1, m_s.blockDepth, ys);
	const Int nx = (Int)xs.size() - 1, ny = (Int)ys.size() - 1;
	for (Int bi = 0; bi < nx; bi++) {
		for (Int bj = 0; bj < ny; bj++) {
			addRect(xs[bi], ys[bj], xs[bi+1], ys[bj+1],
				lineClass(bj, ny), lineClass(bi + 1, nx), lineClass(bj + 1, ny), lineClass(bi, nx));
		}
	}
}

/// Moves the streets of one side of a main street onto those of the other side: always when they
/// would meet it too close together, sometimes when they are near.
void CityGenerator::alignSplits(const std::vector<Real> &fixed, std::vector<Real> &moved)
{
	Real tooClose = m_half[ROAD_MAIN] + m_half[ROAD_SECONDARY] + 10.0f;
	for (size_t i = 1; i + 1 < moved.size(); i++) {
		Real best = 1e9f, at = moved[i];
		for (size_t j = 1; j + 1 < fixed.size(); j++) {
			Real d = (Real)fabs(moved[i] - fixed[j]);
			if (d < best) {
				best = d;
				at = fixed[j];
			}
		}
		if (best < tooClose || (best < m_s.blockWidth * 0.5f && m_rnd.chance(35))) moved[i] = at;
	}
}

/// A main street along the long side, side streets on both sides of it. Some side streets line up
/// with one on the other side and cross the main street, the others meet it in a T. Two T
/// junctions too close together become a crossing.
void CityGenerator::makeLinearBlocks(void)
{
	Bool wide = (m_x1 - m_x0) >= (m_y1 - m_y0);
	Real u0 = wide ? m_y0 : m_x0, u1 = wide ? m_y1 : m_x1;
	Real v0 = wide ? m_x0 : m_y0, v1 = wide ? m_x1 : m_y1;
	Real mid = (Real)floor((u0 + u1) / 2 + m_rnd.real(-1.0f, 1.0f) * m_s.variation * 0.0015f * (u1 - u0) + 0.5f);
	std::vector<Real> sides[2];
	makeSplits(v0, v1, m_s.blockWidth, sides[0]);
	makeSplits(v0, v1, m_s.blockWidth, sides[1]);
	alignSplits(sides[0], sides[1]);
	const Int ring = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;
	for (Int s = 0; s < 2; s++) {
		Real ua = s == 0 ? u0 : mid, ub = s == 0 ? mid : u1;
		Int lowU = s == 0 ? ring : ROAD_MAIN;
		Int highU = s == 0 ? ROAD_MAIN : ring;
		const Int m = (Int)sides[s].size() - 1;
		for (Int j = 0; j < m; j++) {
			if (sides[s][j+1] - sides[s][j] < 1.0f) continue;
			Int lowV = j > 0 ? ROAD_SECONDARY : ring;
			Int highV = j < m - 1 ? ROAD_SECONDARY : ring;
			if (wide) addRect(sides[s][j], ua, sides[s][j+1], ub, lowU, highV, highU, lowV);
			else addRect(ua, sides[s][j], ub, sides[s][j+1], lowV, highU, highV, lowU);
		}
	}
}

/// Cuts the block to the side of the line a*x + b*y = c where a*x + b*y <= c. The new side, along
/// the line, gets road class cls.
void CityGenerator::clipBlock(CityPoly &poly, Real a, Real b, Real c, Int cls)
{
	CityPoly out;
	Int n = (Int)poly.p.size();
	for (Int i = 0; i < n; i++) {
		const CityPt &s = poly.p[i];
		const CityPt &e = poly.p[(i + 1) % n];
		Real ds = a*s.x + b*s.y - c, de = a*e.x + b*e.y - c;
		Bool sIn = ds <= 0.01f, eIn = de <= 0.01f;
		if (sIn) {
			out.p.push_back(s);
			out.road.push_back(poly.road[i]);
			out.curve.push_back(poly.curved(i));
		}
		if (sIn != eIn) {
			Real t = ds / (ds - de);
			out.p.push_back(makePt(s.x + (e.x - s.x) * t, s.y + (e.y - s.y) * t));
			out.road.push_back(sIn ? cls : poly.road[i]);	// going out: along the cut. Coming in: the side goes on.
			out.curve.push_back(sIn ? false : poly.curved(i));
		}
	}
	out.plaza = poly.plaza;
	// A side of no length is dropped; the side before it now ends at the same spot.
	for (Int k = 0; k < (Int)out.p.size() && out.p.size() >= 3; ) {
		if (distance(out.p[k], out.p[(k + 1) % out.p.size()]) < 0.5f) {
			out.p.erase(out.p.begin() + k);
			out.road.erase(out.road.begin() + k);
			out.curve.erase(out.curve.begin() + k);
		} else {
			k++;
		}
	}
	poly = out;
}

/// Shapes of the new streets.
enum { CUT_STRAIGHT, CUT_BEND, CUT_JOG, CUT_Y, CUT_SHAPES };

static const Real COS45 = 0.70710678f;

/// (x, y) turned by 45 degrees, left for turn 1, right for turn -1.
static void turn45(Real *x, Real *y, Int turn)
{
	Real ox = *x, oy = *y;
	*x = (ox - turn * oy) * COS45;
	*y = (turn * ox + oy) * COS45;
}

/// The first side of the polygon ahead of p; -1 for none. *dist is how far, *side its direction.
static Int firstSide(const std::vector<CityPt> &poly, const CityPt &p, Real hx, Real hy, Real *dist, CityPt *side)
{
	Int best = -1;
	*dist = 1e9f;
	for (Int i = 0; i < (Int)poly.size(); i++) {
		CityPt a;
		Real dx, dy, len;
		polySide(poly, i, &a, &dx, &dy, &len);
		Real den = hx * dy - hy * dx;
		if ((Real)fabs(den) < 1e-3f) continue;
		Real t = ((a.x - p.x) * dy - (a.y - p.y) * dx) / den;
		Real s = ((a.x - p.x) * hy - (a.y - p.y) * hx) / den;
		if (t < 1.0f || t >= *dist || s < -0.01f || s > len + 0.01f) continue;
		best = i;
		*dist = t;
		*side = makePt(dx, dy);
	}
	return best;
}

/// The corner of the block at p, added on the side through p if there is none. -1: p is not on it.
static Int cornerAt(CityPoly &poly, const CityPt &p)
{
	Int i, n = (Int)poly.p.size();
	for (i = 0; i < n; i++) {
		if (distance(poly.p[i], p) < 0.5f) return i;
	}
	for (i = 0; i < n; i++) {
		CityPt a;
		Real dx, dy, len;
		polySide(poly.p, i, &a, &dx, &dy, &len);
		Real t = (p.x - a.x) * dx + (p.y - a.y) * dy;
		if (t < 0 || t > len || (Real)fabs((p.y - a.y) * dx - (p.x - a.x) * dy) > 0.5f) continue;
		poly.p.insert(poly.p.begin() + i + 1, p);
		poly.road.insert(poly.road.begin() + i + 1, poly.road[i]);
		return i + 1;
	}
	return -1;
}

/// Cuts the block in two along a path between two spots on its sides.
static Bool splitBlock(const CityPoly &whole, const std::vector<CityPt> &path, Int cls, CityPoly out[2])
{
	CityPoly poly = whole;
	if (cornerAt(poly, path.front()) < 0) return false;
	const Int last = cornerAt(poly, path.back());
	const Int first = cornerAt(poly, path.front());	// again: adding the other corner can move it
	if (last < 0 || first == last) return false;
	const Int n = (Int)poly.p.size(), m = (Int)path.size();
	for (Int part = 0; part < 2; part++) {
		out[part] = CityPoly();
		Int from = part == 0 ? first : last, to = part == 0 ? last : first;
		for (Int k = from; k != to; k = (k + 1) % n) {
			out[part].p.push_back(poly.p[k]);
			out[part].road.push_back(poly.road[k]);
		}
		// Back along the path.
		for (Int j = 0; j < m - 1; j++) {
			out[part].p.push_back(part == 0 ? path[m - 1 - j] : path[j]);
			out[part].road.push_back(cls);
		}
	}
	return true;
}

/// Width of a road class as the junctions are drawn, a little more than the road.
Real CityGenerator::junctionWidth(Int cls) const
{
	return m_half[cls] * 2.2f;
}

/// Adds a junction or bend to the cut if there is room for it. On a T from the other side of the
/// street (square: this street meets it at 90 degrees too) it makes a crossing.
Bool CityGenerator::addNode(CityCut *cut, const CityPt &p, Real reach, Bool square)
{
	size_t i;
	for (i = 0; i < m_nodes.size(); i++) {
		Real d = distance(m_nodes[i].p, p);
		if (d < 0.5f && square && m_nodes[i].tee) continue;
		if (d < m_nodes[i].reach + reach + 10.0f) return false;
	}
	for (i = 0; i < cut->nodes.size(); i++) {
		if (distance(cut->nodes[i].p, p) < cut->nodes[i].reach + reach + 10.0f) return false;
	}
	CityNode node;
	node.p = p;
	node.reach = reach;
	node.tee = square;
	cut->nodes.push_back(node);
	return true;
}

/// A new street along (hx, hy) meets a side of the block at p: at 90 degrees, or at 45 (an angled
/// Y) if both are the same road type. Main streets only end at the box or at main streets.
Bool CityGenerator::addSideNode(CityCut *cut, const CityPoly &poly, Int side, const CityPt &dir, const CityPt &p, Real hx, Real hy)
{
	const Int road = poly.road[side];
	const Real along = (Real)fabs(dir.x * hx + dir.y * hy);
	const Bool square = along < 0.02f;
	if (!square) {
		if ((Real)fabs(along - COS45) > 0.02f || road == ROAD_NONE) return false;
		if (m_roadName[road].compareNoCase(m_roadName[cut->cls]) != 0) return false;
	}
	const Bool onBox = p.x < m_x0 + 1 || p.x > m_x1 - 1 || p.y < m_y0 + 1 || p.y > m_y1 - 1;
	if (cut->cls == ROAD_MAIN && road != ROAD_MAIN && !onBox) return false;
	const Real width = max(junctionWidth(road), junctionWidth(cut->cls));
	return addNode(cut, p, width * (square ? 0.6f : 1.1f), square);
}

/// Goes on straight from the path's end to the first side of the block.
Bool CityGenerator::finishPath(CityCut *cut, const CityPoly &poly, std::vector<CityPt> &path, Real hx, Real hy)
{
	Real dist;
	CityPt dir;
	const CityPt from = path.back();
	const Int side = firstSide(poly.p, from, hx, hy, &dist, &dir);
	if (side < 0) return false;
	const CityPt p = makePt(from.x + hx * dist, from.y + hy * dist);
	if (!addSideNode(cut, poly, side, dir, p, hx, hy)) return false;
	path.push_back(p);
	return true;
}

/// Goes on along (hx, hy), some part (lo..hi) of the way to the side ahead, to a bend or a fork.
Bool CityGenerator::extendPath(CityCut *cut, const CityPoly &poly, std::vector<CityPt> &path, Real hx, Real hy, Real lo, Real hi, Real reach)
{
	Real dist;
	CityPt dir;
	const CityPt from = path.back();
	if (firstSide(poly.p, from, hx, hy, &dist, &dir) < 0) return false;
	const Real go = dist * m_rnd.real(lo, hi);
	const CityPt p = makePt(from.x + hx * go, from.y + hy * go);
	if (!addNode(cut, p, reach, false)) return false;
	path.push_back(p);
	return true;
}

/// One random street of that shape through the block. False if it doesn't work out.
Bool CityGenerator::randomCut(const CityPoly &poly, Int shape, Int cls, CityCut *cut)
{
	cut->paths.clear();
	cut->nodes.clear();
	cut->cls = cls;
	const Int n = (Int)poly.p.size();
	const Real width = junctionWidth(cls);

	// It starts on a side, a long one more often, near its middle or across from a T.
	Real total = 0;
	Int i;
	for (i = 0; i < n; i++) total += distance(poly.p[i], poly.p[(i + 1) % n]);
	Real at = m_rnd.real(0, total);
	Int side = 0;
	for (i = 0; i < n; i++) {
		side = i;
		at -= distance(poly.p[i], poly.p[(i + 1) % n]);
		if (at < 0) break;
	}
	CityPt a;
	Real dx, dy, len;
	polySide(poly.p, side, &a, &dx, &dy, &len);
	Real t = len * (0.5f + m_rnd.real(-1.0f, 1.0f) * (0.1f + 0.003f * m_s.variation));
	CityPt start = makePt(a.x + dx * t, a.y + dy * t);
	Bool fromTee = false;
	if (m_rnd.chance(35)) {
		std::vector<Int> tees;
		for (i = 0; i < (Int)m_nodes.size(); i++) {
			const CityPt &q = m_nodes[i].p;
			Real s = (q.x - a.x) * dx + (q.y - a.y) * dy;
			if (m_nodes[i].tee && s > 1 && s < len - 1 && (Real)fabs((q.y - a.y) * dx - (q.x - a.x) * dy) < 0.5f) tees.push_back(i);
		}
		if (!tees.empty()) {
			start = m_nodes[tees[m_rnd.range(0, (Int)tees.size() - 1)]].p;
			fromTee = true;
		}
	}
	Real hx = -dy, hy = dx;	// inside
	if (!fromTee && m_rnd.chance(40)) turn45(&hx, &hy, m_rnd.chance(50) ? 1 : -1);
	if (!addSideNode(cut, poly, side, makePt(dx, dy), start, hx, hy)) return false;

	std::vector<CityPt> path;
	path.push_back(start);
	Int turn = m_rnd.chance(50) ? 1 : -1;
	if (shape == CUT_BEND || shape == CUT_JOG) {
		if (!extendPath(cut, poly, path, hx, hy, 0.25f, 0.7f, width * 0.5f)) return false;
		turn45(&hx, &hy, turn);
	}
	if (shape == CUT_JOG) {
		if (!extendPath(cut, poly, path, hx, hy, 0.2f, 0.5f, width * 0.5f)) return false;
		turn45(&hx, &hy, -turn);
	}
	if (shape != CUT_Y) {
		if (!finishPath(cut, poly, path, hx, hy)) return false;
		cut->paths.push_back(path);
		return true;
	}

	// The fork: both legs turn 45 degrees off, as the renderer draws its Y. A leg can bend again.
	if (!extendPath(cut, poly, path, hx, hy, 0.2f, 0.65f, width * 0.7f)) return false;
	const CityPt fork = path.back();
	for (Int leg = 0; leg < 2; leg++) {
		if (leg == 1) {
			path.clear();
			path.push_back(fork);
		}
		Real lx = hx, ly = hy;
		turn45(&lx, &ly, leg == 0 ? 1 : -1);
		if (m_rnd.chance(60)) {
			if (!extendPath(cut, poly, path, lx, ly, 0.3f, 0.7f, width * 0.5f)) return false;
			turn45(&lx, &ly, m_rnd.chance(50) ? 1 : -1);
		}
		if (!finishPath(cut, poly, path, lx, ly)) return false;
		cut->paths.push_back(path);
	}
	return true;
}

/// Room for buildings behind the sidewalks on every side of the block.
Bool CityGenerator::isRoomy(const CityPoly &poly) const
{
	const Int n = (Int)poly.p.size();
	if (n < 3) return false;
	std::vector<Real> off(n);
	Int i;
	for (i = 0; i < n; i++) off[i] = (poly.road[i] ? m_half[poly.road[i]] + m_walkOuter : 0) + 25.0f;
	std::vector<CityPt> lot;
	if (!insetPoly(poly.p, &off[0], &lot)) return false;
	// In a block with an inner corner a side can still end up too close to one across from it.
	for (size_t k = 0; k < lot.size(); k++) {
		if (!insidePoly(poly.p, lot[k].x, lot[k].y, 0)) return false;
		for (i = 0; i < n; i++) {
			CityPt a;
			Real dx, dy, len;
			polySide(poly.p, i, &a, &dx, &dy, &len);
			Real t = (lot[k].x - a.x) * dx + (lot[k].y - a.y) * dy;
			t = max(0.0f, min(t, len));
			if (distance(lot[k], makePt(a.x + dx * t, a.y + dy * t)) < off[i] - 1.0f) return false;
		}
	}
	return true;
}

/// The blocks a cut makes, and how good they are: compact ones score better. 0: it can't be used.
Real CityGenerator::applyCut(const CityPoly &poly, const CityCut &cut, Real smallest, std::vector<CityPoly> *out)
{
	out->clear();
	CityPoly parts[2];
	if (!splitBlock(poly, cut.paths[0], cut.cls, parts)) return 0;
	if (cut.paths.size() > 1) {
		// The second leg cuts the part it runs in.
		const CityPt &a = cut.paths[1][0], &b = cut.paths[1][1];
		const Int in = insidePoly(parts[0].p, (a.x + b.x) / 2, (a.y + b.y) / 2, 0) ? 0 : 1;
		CityPoly more[2];
		if (!splitBlock(parts[in], cut.paths[1], cut.cls, more)) return 0;
		out->push_back(parts[1 - in]);
		out->push_back(more[0]);
		out->push_back(more[1]);
	} else {
		out->push_back(parts[0]);
		out->push_back(parts[1]);
	}
	Real worst = 1.0f;
	for (size_t i = 0; i < out->size(); i++) {
		const CityPoly &part = (*out)[i];
		const Real area = polyArea(part.p);
		if (area < smallest || !isRoomy(part)) return 0;
		Real around = 0;
		for (size_t k = 0; k < part.p.size(); k++) around += distance(part.p[k], part.p[(k + 1) % part.p.size()]);
		worst = min(worst, 4 * PI * area / (around * around));
	}
	return worst;
}

/// Cuts the blocks of work by one random street after another until they have the block size, and
/// moves them to m_blocks. The first streets are main streets, as many as mains. m_nodes has the
/// junctions and bends that are there already.
void CityGenerator::cutBlocks(std::vector<CityPoly> &work, Int mains)
{
	const Real target = max(m_s.blockWidth * m_s.blockDepth, 2500.0f);
	Bool keptBig = m_s.landmarks <= 0 || m_set->landmarks.empty();
	static const Int weights[2][CUT_SHAPES] = { { 35, 25, 15, 25 }, { 15, 30, 25, 30 } };	// secondary, main

	while (!work.empty()) {
		// The biggest block is cut next, so the first streets are the long ones.
		size_t big = 0, w;
		for (w = 1; w < work.size(); w++) {
			if (polyArea(work[w].p) > polyArea(work[big].p)) big = w;
		}
		const CityPoly poly = work[big];
		work.erase(work.begin() + big);
		const Real size = polyArea(poly.p) / target;
		Bool done = size < 1.6f + m_rnd.real(0, 0.006f) * m_s.variation;
		if (!done && !keptBig && size > 2.8f && size < 5.0f && poly.p.size() == 4 && isConvex(poly.p)) {
			keptBig = done = true;	// one for a landmark
		}
		if (!done && size < 3.5f && m_rnd.chance(10)) done = true;

		CityCut best;
		std::vector<CityPoly> bestParts;
		Bool isMain = mains > 0;
		for (Int round = 0; round < 8 && !done && bestParts.empty(); round++) {
			if (round == 4) isMain = false;
			Int shape = CUT_STRAIGHT;
			if (round != 3 && round != 7) {
				Int r = m_rnd.range(0, 99);
				for (shape = 0; shape < CUT_SHAPES - 1; shape++) {
					r -= weights[isMain ? 1 : 0][shape];
					if (r < 0) break;
				}
			}
			Real bestScore = 0.25f;	// thinner blocks than this are not worth it
			for (Int tries = 0; tries < 40; tries++) {
				CityCut cut;
				std::vector<CityPoly> parts;
				if (!randomCut(poly, shape, isMain ? ROAD_MAIN : ROAD_SECONDARY, &cut)) continue;
				Real score = applyCut(poly, cut, target * 0.45f, &parts);
				if (score <= bestScore) continue;
				bestScore = score;
				best = cut;
				bestParts = parts;
			}
		}
		if (bestParts.empty()) {
			m_blocks.push_back(poly);
			continue;
		}
		if (best.cls == ROAD_MAIN) mains--;
		for (size_t k = 0; k < best.nodes.size(); k++) {
			Bool crossing = false;
			for (size_t q = 0; q < m_nodes.size() && !crossing; q++) {
				if (distance(m_nodes[q].p, best.nodes[k].p) >= 0.5f) continue;
				m_nodes[q].tee = false;
				crossing = true;
			}
			if (!crossing) m_nodes.push_back(best.nodes[k]);
		}
		work.insert(work.end(), bestParts.begin(), bestParts.end());
	}
}

/// Streets like those of the Bear Town map: they run straight, bend 45 degrees and go on, fork in
/// a Y, leave another street at 45 degrees (an angled Y) or end on it in a T. The box is cut by one
/// street after another until the blocks have the block size. Every street goes in one of eight
/// directions, so each junction is one the road renderer has a piece for.
void CityGenerator::makeIrregularBlocks(void)
{
	m_nodes.clear();
	const Int edge = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;
	CityPoly box;
	box.p.push_back(makePt(m_x0, m_y0));
	box.p.push_back(makePt(m_x1, m_y0));
	box.p.push_back(makePt(m_x1, m_y1));
	box.p.push_back(makePt(m_x0, m_y1));
	Int i;
	for (i = 0; i < 4; i++) {
		box.road.push_back(edge);
		CityNode node;
		node.p = box.p[i];
		node.reach = junctionWidth(edge) * 0.5f;
		node.tee = false;
		m_nodes.push_back(node);
	}

	const Real target = max(m_s.blockWidth * m_s.blockDepth, 2500.0f);
	const Real blocks = polyArea(box.p) / target;
	// About as many main streets as the Grid layout has.
	Int mains = m_s.mainEvery > 0 ? max(1, (Int)floor(2.0f * (Real)sqrt(blocks) / m_s.mainEvery + 0.5f)) : 0;
	std::vector<CityPoly> work;
	work.push_back(box);
	cutBlocks(work, mains);
}

/// A main road around the center: an octagon with a grid and a park inside, main roads out from
/// the middle of its sides, and streets from its slanted sides to the corners of the box. The
/// strip outside is equally wide on every side, so those run at 45 degrees right into the corners.
/// With a road around the box they bend before that and meet it at 90 degrees.
/// The blocks outside are cut like the Irregular ones.
void CityGenerator::makeRingBlocks(void)
{
	m_nodes.clear();
	const Real cx = (m_x0 + m_x1) / 2, cy = (m_y0 + m_y1) / 2;
	const Real hw = (m_x1 - m_x0) / 2, hh = (m_y1 - m_y0) / 2;
	const Real width = max(junctionWidth(ROAD_MAIN), junctionWidth(ROAD_SECONDARY));
	// Room between a bend of the ring and a street next to it.
	const Real beside = width * 1.1f + 15.0f;
	// How much the slanted sides cut off the corners; a street leaves the middle of each.
	const Real slant = max(min(m_s.blockWidth, m_s.blockDepth) * 0.6f, beside * 1.5f);
	const Real strip = max(min(hw, hh) * 0.4f, m_s.blockDepth * 0.8f);
	const Real rx = hw - strip, ry = hh - strip;	// from the middle to the ring
	if (rx < slant + beside || ry < slant + beside) {
		makeGridBlocks();	// no room for a ring
		return;
	}
	const Int edge = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;

	// The streets inside; they only meet the straight sides of the ring.
	std::vector<Real> lines[2];
	size_t k;
	for (Int axis = 0; axis < 2; axis++) {
		const Real mid = axis == 0 ? cx : cy, reach = axis == 0 ? rx : ry;
		const Real block = axis == 0 ? m_s.blockWidth : m_s.blockDepth;
		const Real inner = reach - slant - beside;
		std::vector<Real> &at = lines[axis];
		if (2 * inner < max(block * 0.6f, 2 * beside)) at.push_back(mid);
		else makeSplits(mid - inner, mid + inner, block, at);
		at.insert(at.begin(), mid - reach);
		at.push_back(mid + reach);
	}
	const std::vector<Real> &xs = lines[0], &ys = lines[1];
	const Int nx = (Int)xs.size() - 1, ny = (Int)ys.size() - 1;
	const Int mx = (nx + 1) / 2, my = (ny + 1) / 2;	// the streets that go on out of the ring as main roads
	for (Int i = 0; i < nx; i++) {
		for (Int j = 0; j < ny; j++) {
			addRect(xs[i], ys[j], xs[i+1], ys[j+1],
				j == 0 ? ROAD_MAIN : ROAD_SECONDARY, i == nx - 1 ? ROAD_MAIN : ROAD_SECONDARY,
				j == ny - 1 ? ROAD_MAIN : ROAD_SECONDARY, i == 0 ? ROAD_MAIN : ROAD_SECONDARY);
			CityPoly &poly = m_blocks.back();
			if ((i == 0 || i == nx - 1) && (j == 0 || j == ny - 1)) {
				const Real a = i == 0 ? -COS45 : COS45, b = j == 0 ? -COS45 : COS45;
				clipBlock(poly, a, b, a * cx + b * cy + (rx + ry - slant) * COS45, ROAD_MAIN);
			}
			if (nx >= 3 && ny >= 3 && i == min(mx, nx - 2) && j == min(my, ny - 2)) poly.plaza = true;	// a park
		}
	}

	// The roads out, counterclockwise from the east: where they leave the ring and the box, and
	// the bend of the ring after each.
	const Real sx = xs[mx], sy = ys[my];
	const Real fromAt[8][2] = {
		{ cx + rx, sy }, { cx + rx - slant / 2, cy + ry - slant / 2 },
		{ sx, cy + ry }, { cx - rx + slant / 2, cy + ry - slant / 2 },
		{ cx - rx, sy }, { cx - rx + slant / 2, cy - ry + slant / 2 },
		{ sx, cy - ry }, { cx + rx - slant / 2, cy - ry + slant / 2 } };
	const Real toAt[8][2] = {
		{ m_x1, sy }, { m_x1, m_y1 }, { sx, m_y1 }, { m_x0, m_y1 },
		{ m_x0, sy }, { m_x0, m_y0 }, { sx, m_y0 }, { m_x1, m_y0 } };
	const Real bendAt[8][2] = {
		{ cx + rx, cy + ry - slant }, { cx + rx - slant, cy + ry },
		{ cx - rx + slant, cy + ry }, { cx - rx, cy + ry - slant },
		{ cx - rx, cy - ry + slant }, { cx - rx + slant, cy - ry },
		{ cx + rx - slant, cy - ry }, { cx + rx, cy - ry + slant } };
	CityPt from[8], to[8], bend[8];
	Int r;
	for (r = 0; r < 8; r++) {
		from[r] = makePt(fromAt[r][0], fromAt[r][1]);
		to[r] = makePt(toAt[r][0], toAt[r][1]);
		bend[r] = makePt(bendAt[r][0], bendAt[r][1]);
	}
	// With an edge road: where the streets to the corners bend, and if the corner comes after their
	// new end, counterclockwise, or before it.
	CityPt mid[8], corner[8];
	Bool after[8];
	for (r = 1; r < 8 && edge != ROAD_NONE; r += 2) {
		const Bool alongX = m_rnd.chance(50);
		const Real part = m_rnd.real(0.4f, 0.55f);
		corner[r] = to[r];
		mid[r] = makePt(from[r].x + (to[r].x - from[r].x) * part, from[r].y + (to[r].y - from[r].y) * part);
		to[r] = alongX ? makePt(corner[r].x, mid[r].y) : makePt(mid[r].x, corner[r].y);
		after[r] = alongX == (r == 1 || r == 5);
	}
	std::vector<CityPoly> work;
	CityNode node;
	node.tee = false;
	for (r = 0; r < 8; r++) {
		const Int next = (r + 1) % 8;
		const Bool bends = edge != ROAD_NONE && r % 2 == 1, nextBends = edge != ROAD_NONE && r % 2 == 0;
		const Int cls = r % 2 == 0 ? ROAD_MAIN : ROAD_SECONDARY, nextCls = r % 2 == 0 ? ROAD_SECONDARY : ROAD_MAIN;
		CityPoly poly;
		poly.p.push_back(from[r]);
		poly.road.push_back(cls);
		if (bends) {
			poly.p.push_back(mid[r]);
			poly.road.push_back(cls);
		}
		poly.p.push_back(to[r]);
		poly.road.push_back(edge);
		if ((bends && after[r]) || (nextBends && !after[next])) {
			poly.p.push_back(corner[bends ? r : next]);
			poly.road.push_back(edge);
		}
		poly.p.push_back(to[next]);
		poly.road.push_back(nextCls);
		if (nextBends) {
			poly.p.push_back(mid[next]);
			poly.road.push_back(nextCls);
		}
		poly.p.push_back(from[next]);
		poly.road.push_back(ROAD_MAIN);
		poly.p.push_back(bend[r]);
		poly.road.push_back(ROAD_MAIN);
		work.push_back(poly);
		node.p = from[r];
		node.reach = width * 0.6f;
		m_nodes.push_back(node);
		node.p = to[r];
		node.reach = width * 0.7f;
		m_nodes.push_back(node);
		node.p = bend[r];
		node.reach = width * 0.5f;
		m_nodes.push_back(node);
		if (bends) {
			node.p = mid[r];
			m_nodes.push_back(node);
			node.p = corner[r];
			m_nodes.push_back(node);
		}
	}
	// The other streets that end on the ring from inside: one outside can go on from there.
	node.tee = true;
	node.reach = width * 0.6f;
	for (k = 1; k + 1 < xs.size(); k++) {
		if ((Int)k == mx) continue;
		node.p = makePt(xs[k], cy - ry);
		m_nodes.push_back(node);
		node.p = makePt(xs[k], cy + ry);
		m_nodes.push_back(node);
	}
	for (k = 1; k + 1 < ys.size(); k++) {
		if ((Int)k == my) continue;
		node.p = makePt(cx - rx, ys[k]);
		m_nodes.push_back(node);
		node.p = makePt(cx + rx, ys[k]);
		m_nodes.push_back(node);
	}
	cutBlocks(work, 0);
}

/// The pieces of the Super blocks layout, as cells (x, y), in one turn.
struct CityShape
{
	Int count;
	Int cells[4][2];
	Int weight;
};

static const CityShape s_shapes[] =
{
	{ 4, { {0,0}, {1,0}, {2,0}, {1,1} }, 3 },	// T
	{ 4, { {0,0}, {1,0}, {0,1}, {0,2} }, 3 },	// L
	{ 4, { {0,0}, {1,0}, {1,1}, {1,2} }, 3 },	// J
	{ 4, { {0,0}, {1,0}, {0,1}, {1,1} }, 2 },	// square
	{ 3, { {0,0}, {1,0}, {2,0}, {0,0} }, 1 },	// bar of 3
	{ 2, { {0,0}, {1,0}, {0,0}, {0,0} }, 1 },	// bar of 2
};
#define NUM_SHAPES (sizeof(s_shapes) / sizeof(s_shapes[0]))

/// One side of a cell on the outline of a piece, in grid points.
struct CityEdge
{
	Int x0, y0, x1, y1;
	Int dir;	///< 0 east, 1 north, 2 west, 3 south
};

/// Blocks shaped like game pieces (T, L, J, squares and bars) that fill the whole box: the box is
/// cut into cells of the block size, every cell goes to a piece, and streets only run between the
/// pieces. Like Linear, a main street along the long side cuts the box in two; no piece crosses it.
void CityGenerator::makeSuperBlocks(void)
{
	std::vector<Real> xs, ys;
	makeSplits(m_x0, m_x1, m_s.blockWidth, xs);
	makeSplits(m_y0, m_y1, m_s.blockDepth, ys);
	const Int nx = (Int)xs.size() - 1, ny = (Int)ys.size() - 1;
	const Bool wide = (m_x1 - m_x0) >= (m_y1 - m_y0);
	// The main street: a grid line across the short side, near the middle.
	Int across = wide ? ny : nx;
	Int mainLine = across >= 2 ? across / 2 : -1;
	if (across >= 5 && m_s.variation > 0) mainLine += m_rnd.range(-1, 1);
	#define SIDE_OF(i, j) (mainLine < 0 ? 0 : ((wide ? (j) : (i)) >= mainLine ? 1 : 0))

	// Fill the cells with pieces, in order: a piece always covers the first free cell.
	std::vector<Int> owner(nx * ny, -1);
	Int pieces = 0;
	Int total = 0;
	size_t sh;
	for (sh = 0; sh < NUM_SHAPES; sh++) total += s_shapes[sh].weight;
	Int i, j, k;
	for (j = 0; j < ny; j++) {
		for (i = 0; i < nx; i++) {
			if (owner[i * ny + j] >= 0) continue;
			Int cells[4][2];
			Int count = 0;
			// Random pieces first; then bars of 2, then the cell alone.
			for (Int tries = 0; tries < 12 && count == 0; tries++) {
				const CityShape *shape = &s_shapes[NUM_SHAPES - 1];
				if (tries < 10) {
					Int r = m_rnd.range(0, total - 1);
					for (sh = 0; sh < NUM_SHAPES; sh++) {
						r -= s_shapes[sh].weight;
						if (r < 0) {
							shape = &s_shapes[sh];
							break;
						}
					}
				}
				Int turn = tries < 10 ? m_rnd.range(0, 3) : (tries - 10);
				Int c[4][2];
				for (k = 0; k < shape->count; k++) {
					Int x = shape->cells[k][0], y = shape->cells[k][1];
					for (Int t = 0; t < turn; t++) {
						Int tx = -y;
						y = x;
						x = tx;
					}
					c[k][0] = x;
					c[k][1] = y;
				}
				// The cell first in fill order (lowest y, then lowest x) goes on the free cell.
				Int first = 0;
				for (k = 1; k < shape->count; k++) {
					if (c[k][1] < c[first][1] || (c[k][1] == c[first][1] && c[k][0] < c[first][0])) first = k;
				}
				Int fx = c[first][0], fy = c[first][1];
				Bool fits = true;
				for (k = 0; k < shape->count && fits; k++) {
					c[k][0] += i - fx;
					c[k][1] += j - fy;
					Int ci = c[k][0], cj = c[k][1];
					if (ci < 0 || ci >= nx || cj < 0 || cj >= ny || owner[ci * ny + cj] >= 0 || SIDE_OF(ci, cj) != SIDE_OF(i, j)) fits = false;
				}
				if (!fits) continue;
				count = shape->count;
				for (k = 0; k < count; k++) {
					cells[k][0] = c[k][0];
					cells[k][1] = c[k][1];
				}
			}
			if (count == 0) {
				count = 1;
				cells[0][0] = i;
				cells[0][1] = j;
			}
			for (k = 0; k < count; k++) owner[cells[k][0] * ny + cells[k][1]] = pieces;
			pieces++;
		}
	}

	// Each piece's outline: the cell sides with no cell of the piece across, joined into one loop
	// counterclockwise, then straight runs of the same road made one side.
	const Int edge = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;
	for (Int piece = 0; piece < pieces; piece++) {
		std::vector<CityEdge> edges;
		for (i = 0; i < nx; i++) {
			for (j = 0; j < ny; j++) {
				if (owner[i * ny + j] != piece) continue;
				const Int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };	// across the south, east, north, west side
				const Int sx[4][4] = { {0,0,1,0}, {1,0,1,1}, {1,1,0,1}, {0,1,0,0} };	// x0, y0, x1, y1 from the cell
				const Int dirs[4] = { 0, 1, 2, 3 };
				for (k = 0; k < 4; k++) {
					Int oi = i + dx[k], oj = j + dy[k];
					if (oi >= 0 && oi < nx && oj >= 0 && oj < ny && owner[oi * ny + oj] == piece) continue;
					CityEdge e;
					e.x0 = i + sx[k][0];
					e.y0 = j + sx[k][1];
					e.x1 = i + sx[k][2];
					e.y1 = j + sx[k][3];
					e.dir = dirs[k];
					edges.push_back(e);
				}
			}
		}
		if (edges.empty()) continue;
		// Start at the lowest, then leftmost corner, going east: for a rectangle, its south side.
		size_t start = 0, e1;
		for (e1 = 1; e1 < edges.size(); e1++) {
			if (edges[e1].dir != 0) continue;
			if (edges[start].dir != 0 || edges[e1].y0 < edges[start].y0 || (edges[e1].y0 == edges[start].y0 && edges[e1].x0 < edges[start].x0)) start = e1;
		}
		std::vector<CityEdge> loop;
		size_t at = start;
		for (size_t guard = 0; guard <= edges.size(); guard++) {
			loop.push_back(edges[at]);
			size_t next = edges.size();
			for (e1 = 0; e1 < edges.size(); e1++) {
				if (edges[e1].x0 == edges[at].x1 && edges[e1].y0 == edges[at].y1) {
					next = e1;
					break;
				}
			}
			if (next == edges.size() || next == start) break;
			at = next;
		}
		CityPoly poly;
		for (size_t m = 0; m < loop.size(); m++) {
			const CityEdge &e = loop[m];
			Int cls;
			if (e.dir == 0 || e.dir == 2) {
				if (e.y0 == 0 || e.y0 == ny) cls = edge;
				else cls = (wide && e.y0 == mainLine) ? ROAD_MAIN : ROAD_SECONDARY;
			} else {
				if (e.x0 == 0 || e.x0 == nx) cls = edge;
				else cls = (!wide && e.x0 == mainLine) ? ROAD_MAIN : ROAD_SECONDARY;
			}
			if (m > 0 && loop[m-1].dir == e.dir && poly.road.back() == cls) continue;	// the same side goes on
			poly.p.push_back(makePt(xs[e.x0], ys[e.y0]));
			poly.road.push_back(cls);
		}
		if (poly.p.size() >= 3) m_blocks.push_back(poly);
	}
	#undef SIDE_OF
}

/// A strip between the two halves of a double road, u along it. low and high are the streets that
/// meet it from each side; where one lines up with one across, it goes on through the strip.
void CityGenerator::addMedian(Bool uIsX, Real u0, Real u1, Real mid, Real half, const std::vector<Real> &low, const std::vector<Real> &high, Int startCls, Int endCls)
{
	std::vector<Real> cuts;
	cuts.push_back(u0);
	for (size_t i = 0; i < low.size(); i++) {
		if (low[i] < u0 + 1 || low[i] > u1 - 1) continue;
		for (size_t j = 0; j < high.size(); j++) {
			if ((Real)fabs(low[i] - high[j]) < 0.5f) {
				cuts.push_back(low[i]);
				break;
			}
		}
	}
	cuts.push_back(u1);
	std::sort(cuts.begin(), cuts.end());
	for (size_t k = 0; k + 1 < cuts.size(); k++) {
		if (cuts[k+1] - cuts[k] < 1.0f) continue;
		Int from = k == 0 ? startCls : ROAD_SECONDARY;
		Int to = k + 2 == cuts.size() ? endCls : ROAD_SECONDARY;
		if (uIsX) addRect(cuts[k], mid - half, cuts[k+1], mid + half, ROAD_MAIN, to, ROAD_MAIN, from);
		else addRect(mid - half, cuts[k], mid + half, cuts[k+1], from, ROAD_MAIN, to, ROAD_MAIN);
		m_blocks.back().median = true;
	}
}

/// Like the middle of Hong Kong in CHI02: a double main road (two main roads with a strip of trees
/// and lights between them) along the long side, another one across it in the middle, and a grid of
/// blocks in each quarter, some joined into big ones.
void CityGenerator::makeMetropolisBlocks(void)
{
	const Bool wide = (m_x1 - m_x0) >= (m_y1 - m_y0);
	const Real u0 = wide ? m_x0 : m_y0, u1 = wide ? m_x1 : m_y1;
	const Real v0 = wide ? m_y0 : m_x0, v1 = wide ? m_y1 : m_x1;
	// From the middle of the double road to the middle of each half: 19 between them, as in CHI02.
	const Real half = m_half[ROAD_MAIN] + 9.5f;
	const Real least = half + m_half[ROAD_MAIN] + m_half[ROAD_SECONDARY] + 60.0f;	// room for a block beside it
	if (v1 - v0 < 2 * least) {
		makeLinearBlocks();	// no room for a double road
		return;
	}
	const Bool avenue = u1 - u0 >= 2 * max(least, half + m_s.blockWidth);
	const Real sway = m_s.variation * 0.0015f;
	Real vm = (Real)floor((v0 + v1) / 2 + m_rnd.real(-1.0f, 1.0f) * sway * (v1 - v0 - 2 * least) + 0.5f);
	Real um = (Real)floor((u0 + u1) / 2 + m_rnd.real(-1.0f, 1.0f) * sway * (u1 - u0 - 2 * least) + 0.5f);
	const Int edge = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;

	// Streets along the double road, on each side of it; streets to it, in each quarter.
	std::vector<Real> rows[2], cols[2][2];
	makeSplits(v0, vm - half, m_s.blockDepth, rows[0]);
	makeSplits(vm + half, v1, m_s.blockDepth, rows[1]);
	const Int parts = avenue ? 2 : 1;
	Int p, s;
	for (p = 0; p < parts; p++) {
		Real from = p == 0 ? u0 : um + half;
		Real to = (p == 0 && avenue) ? um - half : u1;
		makeSplits(from, to, m_s.blockWidth, cols[p][0]);
		makeSplits(from, to, m_s.blockWidth, cols[p][1]);
		alignSplits(cols[p][0], cols[p][1]);
	}

	// Where streets meet the double road from each side, and the one across it (per side of the
	// first, then per side of the second).
	std::vector<Real> meet[2], cross[2][2];
	Bool keptBig = m_s.landmarks <= 0 || m_set->landmarks.empty();
	for (s = 0; s < 2; s++) {
		for (p = 0; p < parts; p++) {
			// Two streets moved onto the same one leave a column of no width.
			std::vector<Real> us;
			size_t c;
			for (c = 0; c < cols[p][s].size(); c++) {
				if (us.empty() || cols[p][s][c] - us.back() > 1.0f) us.push_back(cols[p][s][c]);
			}
			const std::vector<Real> &vs = rows[s];
			const Int nu = (Int)us.size() - 1, nv = (Int)vs.size() - 1;
			std::vector<Bool> taken(nu * nv, false);
			for (Int i = 0; i < nu; i++) {
				for (Int j = 0; j < nv; j++) {
					if (taken[i * nv + j]) continue;
					Int a = 1, b = 1;
					if (!keptBig && i + 1 < nu && j + 1 < nv && m_rnd.chance(40)) {
						a = b = 2;	// one for a landmark
					} else if (m_rnd.chance(15)) {
						Int shape = m_rnd.range(0, 2);
						a = shape != 1 ? 2 : 1;
						b = shape != 0 ? 2 : 1;
					}
					Int ii, jj;
					Bool fits = i + a <= nu && j + b <= nv;
					for (ii = i; ii < i + a && fits; ii++) {
						for (jj = j; jj < j + b && fits; jj++) {
							if (taken[ii * nv + jj]) fits = false;
						}
					}
					if (!fits) a = b = 1;
					if (a == 2 && b == 2) keptBig = true;
					for (ii = i; ii < i + a; ii++) {
						for (jj = j; jj < j + b; jj++) taken[ii * nv + jj] = true;
					}
					Int lowU = i > 0 ? ROAD_SECONDARY : (p == 0 ? edge : ROAD_MAIN);
					Int highU = i + a < nu ? ROAD_SECONDARY : ((p == 0 && avenue) ? ROAD_MAIN : edge);
					Int lowV = j > 0 ? ROAD_SECONDARY : (s == 0 ? edge : ROAD_MAIN);
					Int highV = j + b < nv ? ROAD_SECONDARY : (s == 0 ? ROAD_MAIN : edge);
					if (wide) addRect(us[i], vs[j], us[i+a], vs[j+b], lowV, highU, highV, lowU);
					else addRect(vs[j], us[i], vs[j+b], us[i+a], lowU, highV, highU, lowV);
					if (lowV == ROAD_MAIN || highV == ROAD_MAIN) {
						if (i > 0) meet[s].push_back(us[i]);
					}
					if (avenue && (p == 0 ? i + a == nu : i == 0) && j > 0) cross[s][p].push_back(vs[j]);
				}
			}
		}
	}

	if (!avenue) {
		addMedian(wide, u0, u1, vm, half, meet[0], meet[1], edge, edge);
		return;
	}
	addMedian(wide, u0, um - half, vm, half, meet[0], meet[1], edge, ROAD_MAIN);
	addMedian(wide, um + half, u1, vm, half, meet[0], meet[1], ROAD_MAIN, edge);
	addMedian(!wide, v0, vm - half, um, half, cross[0][0], cross[0][1], edge, ROAD_MAIN);
	addMedian(!wide, vm + half, v1, um, half, cross[1][0], cross[1][1], ROAD_MAIN, edge);
	// The middle of the crossing.
	std::vector<Real> none;
	addMedian(wide, um - half, um + half, vm, half, none, none, ROAD_MAIN, ROAD_MAIN);
}

static CityPt polarPt(Real cx, Real cy, Real r, Real a)
{
	return makePt(cx + r * (Real)cos(a), cy + r * (Real)sin(a));
}

/// The angles of a ring's points from lo to hi, hi > lo; the ring's angles are from a0 to a0 + 2 PI.
static void arcAngles(const std::vector<Real> &ring, Real lo, Real hi, std::vector<Real> &out)
{
	out.clear();
	for (Int turn = 0; turn < 2; turn++) {
		for (size_t k = 0; k < ring.size(); k++) {
			Real a = ring[k] + turn * 2 * PI;
			if (a >= lo - 1e-4f && a <= hi + 1e-4f && (out.empty() || a - out.back() > 1e-4f)) out.push_back(a);
		}
	}
}

/// A plaza in the middle with four main streets crossing it out to the box, and rings of blocks
/// around it, one block depth apart: like the town square of CHI06. Side streets run from ring to
/// ring about a block width apart; the last ring of blocks is cut by the box.
void CityGenerator::makeRadialBlocks(void)
{
	Real cx = (m_x0 + m_x1) / 2, cy = (m_y0 + m_y1) / 2;
	Real hw = (m_x1 - m_x0) / 2, hh = (m_y1 - m_y0) / 2;
	Real halfMin = min(hw, hh);
	Real step = m_s.blockDepth;
	// The width of each ring stage, from the middle out (the first is the plaza's radius); the
	// last one goes on. Rings that stay inside the box, with room for blocks outside the last one.
	std::vector<Real> widths;
	for (const char *c = m_s.rings.str(); *c; ) {
		char *end;
		Real w = (Real)strtod(c, &end);
		if (end == c) {
			c++;
			continue;
		}
		widths.push_back(max(w, 60.0f));
		c = end;
	}
	std::vector<Real> radii;
	for (Real r = 0; ; ) {
		Real w = widths.empty() ? step : widths[min(radii.size(), widths.size() - 1)];
		if (r + w > halfMin - w * 0.6f) break;
		r += w;
		radii.push_back(r);
	}
	if (radii.empty()) radii.push_back(max(halfMin * 0.5f, 40.0f));
	const Int rings = (Int)radii.size();
	std::vector<Int> ringCls(rings + 1);
	Int k;
	for (k = 0; k < rings; k++) {
		ringCls[k] = (m_s.mainEvery > 0 && (rings - 1 - k) % m_s.mainEvery == 0) ? ROAD_MAIN : ROAD_SECONDARY;
	}
	// One more ring past the box corners: it is cut away, the box edge takes its place.
	radii.push_back((Real)sqrt(hw*hw + hh*hh) * 1.05f + 20.0f);
	ringCls[rings] = ROAD_NONE;

	// The streets out from the middle in each band: band 0 is the plaza, band b is between ring
	// b-1 and ring b. The first street of each quarter is a main street, the same in every band.
	Real a0 = m_rnd.real(-1.0f, 1.0f) * m_s.variation * 0.003f;
	std::vector< std::vector<Real> > rad(rings + 1);
	std::vector< std::vector<Int> > radCls(rings + 1);
	Int b;
	for (b = 0; b <= rings; b++) {
		Int perQuarter = 1;
		if (b > 0) {
			Real outer = b < rings ? radii[b] : halfMin;
			Real mid = (radii[b-1] + max(outer, radii[b-1] + step * 0.5f)) / 2;
			perQuarter = max(1, (Int)floor(PI / 2 * mid / m_s.blockWidth + 0.5f));
		}
		Real d = PI / 2 / perQuarter;
		for (Int q = 0; q < 4; q++) {
			for (Int sct = 0; sct < perQuarter; sct++) {
				Real a = a0 + q * PI / 2 + sct * d;
				if (sct > 0) a += m_rnd.real(-1.0f, 1.0f) * d * 0.3f * m_s.variation / 100.0f;
				rad[b].push_back(a);
				radCls[b].push_back(sct == 0 ? ROAD_MAIN : ROAD_SECONDARY);
			}
		}
	}
	// The points of each ring: where the streets of the bands inside and outside meet it, and
	// enough between them that the ring looks round.
	std::vector< std::vector<Real> > ringAng(rings + 1);
	for (k = 0; k <= rings; k++) {
		std::vector<Real> at = rad[k];
		if (k + 1 <= rings) at.insert(at.end(), rad[k+1].begin(), rad[k+1].end());
		std::sort(at.begin(), at.end());
		std::vector<Real> &ring = ringAng[k];
		for (size_t i = 0; i < at.size(); i++) {
			if (ring.empty() || at[i] - ring.back() > 1e-4f) ring.push_back(at[i]);
		}
		// Pieces about 70 long, as in CHI06, at most 20 degrees. A piece of a ring road shorter than
		// the road is wide draws a stretched triangle, and its sidewalk is squeezed to nothing.
		Real most = min(PI / 9, 70.0f / radii[k]);
		std::vector<Real> full;
		for (size_t j = 0; j < ring.size(); j++) {
			Real from = ring[j];
			Real to = j + 1 < ring.size() ? ring[j+1] : ring[0] + 2 * PI;
			Int pieces = max(1, (Int)floor((to - from) / most + 0.5f));
			for (Int s2 = 0; s2 < pieces; s2++) full.push_back(from + (to - from) * s2 / pieces);
		}
		ring = full;
	}

	const Int edge = m_s.edgeRoad ? ROAD_SECONDARY : ROAD_NONE;
	std::vector<Real> arc;
	for (b = 0; b <= rings; b++) {
		const Int count = (Int)rad[b].size();
		for (Int sct = 0; sct < count; sct++) {
			Real lo = rad[b][sct];
			Real hi = sct + 1 < count ? rad[b][sct+1] : rad[b][0] + 2 * PI;
			Int loCls = radCls[b][sct];
			Int hiCls = radCls[b][(sct + 1) % count];
			CityPoly poly;
			size_t m;
			if (b == 0) {
				// A slice of the plaza: the middle, then its piece of the first ring.
				poly.plaza = true;
				poly.p.push_back(makePt(cx, cy));
				poly.road.push_back(loCls);
				poly.curve.push_back(false);
				arcAngles(ringAng[0], lo, hi, arc);
				for (m = 0; m < arc.size(); m++) {
					Bool last = m + 1 == arc.size();
					poly.p.push_back(polarPt(cx, cy, radii[0], arc[m]));
					poly.road.push_back(last ? hiCls : ringCls[0]);
					poly.curve.push_back(!last);
				}
			} else {
				// Out along the outer ring, in along the street at hi, back along the inner ring, out
				// along the street at lo.
				arcAngles(ringAng[b], lo, hi, arc);
				for (m = 0; m < arc.size(); m++) {
					Bool last = m + 1 == arc.size();
					poly.p.push_back(polarPt(cx, cy, radii[b], arc[m]));
					poly.road.push_back(last ? hiCls : ringCls[b]);
					poly.curve.push_back(!last);
				}
				arcAngles(ringAng[b-1], lo, hi, arc);
				for (m = arc.size(); m-- > 0; ) {
					Bool last = m == 0;
					poly.p.push_back(polarPt(cx, cy, radii[b-1], arc[m]));
					poly.road.push_back(last ? loCls : ringCls[b-1]);
					poly.curve.push_back(!last);
				}
			}
			clipBlock(poly, -1, 0, -m_x0, edge);
			clipBlock(poly, 1, 0, m_x1, edge);
			clipBlock(poly, 0, -1, -m_y0, edge);
			clipBlock(poly, 0, 1, m_y1, edge);
			if (poly.p.size() >= 3 && polyArea(poly.p) > 100.0f) m_blocks.push_back(poly);
		}
	}
}

/// The streets, from the block sides: every side with a road, cut where a street corner lies on it,
/// each piece once with the biggest road class that uses it. Roads of different types don't join:
/// a street ends at the edge of a main road of another type, without sharing its point. With the
/// set's EndCaps that end gets an end cap, as in Bear Town.
void CityGenerator::makeRoads(void)
{
	std::vector<CityPt> nodes;
	std::vector<CitySeg> sides;
	size_t i, j;

	for (i = 0; i < m_blocks.size(); i++) {
		const CityPoly &poly = m_blocks[i];
		Int n = (Int)poly.p.size();
		std::vector<Int> ids(n);
		for (Int k = 0; k < n; k++) {
			Int found = -1;
			for (j = 0; j < nodes.size() && found < 0; j++) {
				if (fabs(nodes[j].x - poly.p[k].x) < 0.75f && fabs(nodes[j].y - poly.p[k].y) < 0.75f) found = (Int)j;
			}
			if (found < 0) {
				found = (Int)nodes.size();
				nodes.push_back(poly.p[k]);
			}
			ids[k] = found;
		}
		for (Int s = 0; s < n; s++) {
			if (poly.road[s] == ROAD_NONE) continue;
			CitySeg seg;
			seg.a = ids[s];
			seg.b = ids[(s + 1) % n];
			seg.cls = poly.road[s];
			seg.curve = poly.curved(s);
			if (seg.a != seg.b) sides.push_back(seg);
		}
	}

	// Cut at the corners that lie on a side (T junctions).
	std::vector<CitySeg> pieces;
	for (i = 0; i < sides.size(); i++) {
		const CityPt &a = nodes[sides[i].a];
		const CityPt &b = nodes[sides[i].b];
		Real len = distance(a, b);
		std::vector< std::pair<Real, Int> > cuts;
		cuts.push_back(std::make_pair(0.0f, sides[i].a));
		cuts.push_back(std::make_pair(1.0f, sides[i].b));
		for (j = 0; j < nodes.size(); j++) {
			if ((Int)j == sides[i].a || (Int)j == sides[i].b) continue;
			Real t = ((nodes[j].x - a.x) * (b.x - a.x) + (nodes[j].y - a.y) * (b.y - a.y)) / (len * len);
			if (t <= 0.001f || t >= 0.999f) continue;
			if ((Real)fabs(cross3(a, b, nodes[j])) / len < 0.75f) cuts.push_back(std::make_pair(t, (Int)j));
		}
		std::sort(cuts.begin(), cuts.end());
		for (size_t c = 0; c + 1 < cuts.size(); c++) {
			CitySeg piece;
			piece.a = min(cuts[c].second, cuts[c+1].second);
			piece.b = max(cuts[c].second, cuts[c+1].second);
			piece.cls = sides[i].cls;
			piece.curve = sides[i].curve;
			Bool dup = false;
			for (size_t p = 0; p < pieces.size() && !dup; p++) {
				if (pieces[p].a == piece.a && pieces[p].b == piece.b) {
					pieces[p].cls = max(pieces[p].cls, piece.cls);
					pieces[p].curve = pieces[p].curve || piece.curve;
					dup = true;
				}
			}
			if (!dup) pieces.push_back(piece);
		}
	}

	// Direction of the main road through each node on one, to cut the streets meeting it at an angle.
	std::vector<Bool> onMain(nodes.size(), false);
	std::vector<CityPt> mainDir(nodes.size());
	for (i = 0; i < pieces.size(); i++) {
		if (pieces[i].cls != ROAD_MAIN) continue;
		const CityPt &a = nodes[pieces[i].a];
		const CityPt &b = nodes[pieces[i].b];
		Real len = distance(a, b);
		if (len < 0.01f) continue;
		CityPt d = makePt((b.x - a.x) / len, (b.y - a.y) / len);
		onMain[pieces[i].a] = onMain[pieces[i].b] = true;
		mainDir[pieces[i].a] = mainDir[pieces[i].b] = d;
	}
	Bool twoTypes = m_roadName[ROAD_MAIN].compareNoCase(m_roadName[ROAD_SECONDARY]) != 0;
	for (i = 0; i < pieces.size(); i++) {
		CityPt a = nodes[pieces[i].a];
		CityPt b = nodes[pieces[i].b];
		Int capA = 0, capB = 0;
		if (twoTypes && pieces[i].cls == ROAD_SECONDARY) {
			Real len = distance(a, b);
			Real dx = (b.x - a.x) / len, dy = (b.y - a.y) / len;
			Real cutA = 0, cutB = 0;
			if (onMain[pieces[i].a]) {
				Real sine = (Real)fabs(dx * mainDir[pieces[i].a].y - dy * mainDir[pieces[i].a].x);
				cutA = m_half[ROAD_MAIN] / max(sine, 0.4f);
			}
			if (onMain[pieces[i].b]) {
				Real sine = (Real)fabs(dx * mainDir[pieces[i].b].y - dy * mainDir[pieces[i].b].x);
				cutB = m_half[ROAD_MAIN] / max(sine, 0.4f);
			}
			if (len - cutA - cutB < 10.0f) continue;
			a.x += dx * cutA; a.y += dy * cutA;
			b.x -= dx * cutB; b.y -= dy * cutB;
			// Not on a short piece, like a street through the middle of a double road.
			const Bool caps = m_set->endCaps && len - cutA - cutB > 2 * m_half[ROAD_SECONDARY];
			if (caps && cutA > 0) capA = FLAG_ROAD_JOIN;
			if (caps && cutB > 0) capB = FLAG_ROAD_JOIN;
		}
		addRoad(m_roadName[pieces[i].cls], a, b, !pieces[i].curve, capA, capB);
	}
}

void CityGenerator::build(void)
{
	m_usedLandmark.assign(m_set->landmarks.size(), false);
	if (m_s.layout == CITY_LINEAR) makeLinearBlocks();
	else if (m_s.layout == CITY_IRREGULAR) makeIrregularBlocks();
	else if (m_s.layout == CITY_SUPERBLOCKS) makeSuperBlocks();
	else if (m_s.layout == CITY_RADIAL) makeRadialBlocks();
	else if (m_s.layout == CITY_METROPOLIS) makeMetropolisBlocks();
	else if (m_s.layout == CITY_RING) makeRingBlocks();
	else makeGridBlocks();
	makeRoads();
	for (size_t i = 0; i < m_blocks.size(); i++) {
		doBlock(m_blocks[i]);
	}
}

/// A line along side `side`, moved inside by offset, between the neighbour sides moved inside to
/// past their road and sidewalk (plus extra). The start is *a, the end *e.
void CityGenerator::sideLine(const CityPoly &b, Int side, Real offset, Real neighbourExtra, CityPt *a, CityPt *e)
{
	Int n = (Int)b.p.size();
	std::vector<Real> off(n);
	for (Int k = 0; k < n; k++) {
		off[k] = b.road[k] ? m_half[b.road[k]] + m_walkOuter + neighbourExtra : neighbourExtra;
	}
	off[side] = offset;
	if (!insetSide(b.p, side, &off[0], a, e)) {
		*e = *a;
	}
}

void CityGenerator::doBlock(const CityPoly &b)
{
	if (b.median) {
		doMedian(b);
		return;
	}
	const Int n = (Int)b.p.size();
	std::vector<Real> off(n);
	Int side;
	Bool parking = !b.plaza && m_parkingHalf > 0 && isConvex(b.p) && m_rnd.chance(m_s.parking);

	// Sidewalks: along each road side, touching the road or at the set's SidewalkOffset. Road
	// sides next to each other share their corner, so the sidewalk goes around the block; Sidewalk
	// gaps leaves some sides out.
	if (m_walkWidth > 0) {
		for (side = 0; side < n; side++) off[side] = b.road[side] ? m_half[b.road[side]] + m_walkMid : 0;
		for (side = 0; side < n; side++) {
			if (!b.road[side] || m_rnd.chance(m_s.sidewalkGaps)) continue;
			CityPt a, e;
			if (insetSide(b.p, side, &off[0], &a, &e) && distance(a, e) >= 10.0f) addRoad(m_s.sidewalk, a, e, !b.curved(side));
		}
	}

	// The lot: what is left behind the sidewalks. A landmark takes it whole.
	for (side = 0; side < n; side++) off[side] = b.road[side] ? m_half[b.road[side]] + m_walkOuter + 3.0f : 4.0f;
	std::vector<CityPt> lot;
	Bool haveLot = insetPoly(b.p, &off[0], &lot);
	Bool landmark = haveLot && !parking && !b.plaza && placeLandmark(lot);
	// A walled block: a wall around the lot, then a market, or the buildings, inside it.
	std::vector<CityPt> inner;
	Bool walled = haveLot && !parking && !landmark && !b.plaza && !m_set->walls.empty() && m_rnd.chance(m_s.walls)
		&& doWall(lot, b, &inner);

	// Alleys only in blocks that are rectangles along the map axes.
	if (!parking && !landmark && !walled && !b.plaza && m_alleyHalf > 0 && m_s.layout != CITY_IRREGULAR && m_s.layout != CITY_RADIAL
		&& isRectangle(b.p) && m_rnd.chance(m_s.alleys)) doAlley(b);

	for (side = 0; side < n; side++) {
		if (!b.road[side]) continue;
		doCars(b, side);
		doLights(b, side);
	}

	if (!haveLot) return;
	Real area = polyArea(lot);

	if (parking) {
		doParking(lot);
	} else if (walled && !m_set->market.empty()) {
		doMarket(inner);
	} else if (!landmark && !b.plaza && area >= 3000.0f) {
		for (side = 0; side < n; side++) {
			if (b.road[side]) doBuildings(walled ? inner : lot, b, side);
		}
	}

	// Street props and trash along the streets.
	for (side = 0; side < n; side++) {
		if (!b.road[side]) continue;
		CityPt a, e;
		Real walkMid = m_walkWidth > 0 ? m_half[b.road[side]] + m_walkMid + m_walkWidth * 0.25f : m_half[b.road[side]] + 6.0f;
		sideLine(b, side, walkMid, 2.0f, &a, &e);
		Real len = distance(a, e);
		if (len < 10.0f) continue;
		Real dx = (e.x - a.x) / len, dy = (e.y - a.y) / len;
		Real faceRoad = (Real)atan2(-dx, dy);	// toward the outside of the block
		Int count = (Int)(len / 120.0f * m_s.streetProps / 50.0f);
		for (Int i = 0; i < count && !m_set->streetProps.empty(); i++) {
			Real t = m_rnd.real(0, len);
			placeProp(m_set->streetProps, a.x + dx*t, a.y + dy*t, faceRoad, false);
		}
		count = (Int)(len / 60.0f * m_s.trash / 50.0f);
		for (Int j = 0; j < count && !m_set->trash.empty(); j++) {
			Real t = m_rnd.real(0, len);
			Real across = m_rnd.real(-(walkMid - m_half[b.road[side]]) - 4.0f, 12.0f);	// from the road edge into the lot
			placeProp(m_set->trash, a.x + dx*t - dy*across, a.y + dy*t + dx*across, 0, true);
		}
	}

	// Trash and bushes in the lot, around the buildings. Parking blocks stay empty.
	if (parking) return;
	Real bx0 = lot[0].x, bx1 = lot[0].x, by0 = lot[0].y, by1 = lot[0].y;
	for (size_t k = 1; k < lot.size(); k++) {
		bx0 = min(bx0, lot[k].x); bx1 = max(bx1, lot[k].x);
		by0 = min(by0, lot[k].y); by1 = max(by1, lot[k].y);
	}
	Int trash = (Int)(area / 6000.0f * m_s.trash / 50.0f);
	Int bushes = (Int)(area / 2500.0f * m_s.bushes / 50.0f);
	if (b.plaza) bushes *= 4;	// a park, full of trees
	for (Int i = 0; i < trash + bushes; i++) {
		Real x = m_rnd.real(bx0, bx1), y = m_rnd.real(by0, by1);
		if (!insidePoly(lot, x, y, 0)) continue;
		const std::vector<CityItem> &list = i < trash ? m_set->trash : m_set->bushes;
		if (!list.empty()) placeProp(list, x, y, 0, true);
	}
}

/// The strip between the halves of a double road: pairs of street lights back to back, trees
/// between them, nothing else.
void CityGenerator::doMedian(const CityPoly &b)
{
	// Blocks are rectangles here: 0 south, 1 east, 2 north, 3 west.
	const Real w = b.p[2].x - b.p[0].x, h = b.p[2].y - b.p[0].y;
	const Bool alongX = w > h;
	const Real len = max(w, h), across = min(w, h);
	if (len < across * 1.2f) return;	// the middle of the crossing
	const Real gap = across / 2 - m_half[ROAD_MAIN];	// from the middle to the road's edge
	const Real t0 = m_half[b.road[alongX ? 3 : 0]] + gap;
	const Real t1 = len - m_half[b.road[alongX ? 1 : 2]] - gap;
	if (t1 - t0 < 20.0f) return;
	const Real dx = alongX ? 1.0f : 0.0f, dy = alongX ? 0.0f : 1.0f;
	const CityPt a = alongX ? makePt(b.p[0].x, b.p[0].y + across / 2) : makePt(b.p[0].x + across / 2, b.p[0].y);
	Int i;
	if (m_s.lights > 0 && !m_set->lights.empty()) {
		const Real spacing = 120.0f * 100.0f / m_s.lights;
		const Int count = max(1, (Int)((t1 - t0) / spacing));
		for (i = 0; i < count; i++) {
			Real t = t0 + (i + 0.5f) * (t1 - t0) / count;
			for (Int side = -1; side <= 1; side += 2) {
				Real nx = -dy * side, ny = dx * side;	// to the half on this side
				placeProp(m_set->lights, a.x + dx*t + nx*gap*0.6f, a.y + dy*t + ny*gap*0.6f, (Real)atan2(ny, nx) + m_set->lightAngle, false);
			}
		}
	}
	if (m_s.bushes > 0 && !m_set->bushes.empty()) {
		const Int count = (Int)((t1 - t0) / 50.0f * m_s.bushes / 50.0f);
		for (i = 0; i < count; i++) {
			Real t = t0 + (i + m_rnd.real(0.3f, 0.7f)) * (t1 - t0) / count;
			placeProp(m_set->bushes, a.x + dx*t, a.y + dy*t, 0, true);
		}
	}
}

/// One alley piece. Straight pieces use the panel's corners; a diagonal piece has none, and an end
/// cap on its outer end (its second point).
void CityGenerator::addAlleyPiece(const CityPt &a, const CityPt &b, Bool straight, Bool capEnd)
{
	if (!addRoad(m_s.alleyRoad, a, b, straight, 0, capEnd ? FLAG_ROAD_JOIN : 0)) return;
	Real len = distance(a, b);
	m_obstacles.push_back(makeBox((a.x + b.x) / 2, (a.y + b.y) / 2, (Real)atan2(b.y - a.y, b.x - a.x), len / 2, m_alleyHalf + 3.0f));
}

/// An alley through the block. It ends at the edge of the streets without joining them: straight
/// ends have no cap, diagonal ends have one. A diagonal from street to street has a middle point,
/// so both its ends get their cap.
void CityGenerator::doAlley(const CityPoly &b)
{
	// Blocks are rectangles here: 0 south, 1 east, 2 north, 3 west.
	Real x0 = b.p[0].x, y0 = b.p[0].y, x1 = b.p[2].x, y1 = b.p[2].y;
	Bool road[4];
	for (Int s = 0; s < 4; s++) road[s] = b.road[s] != ROAD_NONE;
	// Where the alley ends: the edge of each street.
	Real ex0 = x0 + (road[3] ? m_half[b.road[3]] : 0);
	Real ex1 = x1 - (road[1] ? m_half[b.road[1]] : 0);
	Real ey0 = y0 + (road[0] ? m_half[b.road[0]] : 0);
	Real ey1 = y1 - (road[2] ? m_half[b.road[2]] : 0);
	Real w = ex1 - ex0, h = ey1 - ey0;
	if (w < 80.0f || h < 80.0f) return;

	Bool vertical = road[0] && road[2];		// south to north
	Bool horizontal = road[1] && road[3];	// west to east
	for (Int tries = 0; tries < 5; tries++) {
		Int shape = m_rnd.range(0, 9);	// 0-2 straight, 3-4 T, 5-6 L, 7-8 diagonal, 9 straight then diagonal
		Bool useVertical = vertical && (!horizontal || m_rnd.chance(50));
		if (shape <= 4 || shape >= 7) {
			if (!vertical && !horizontal) continue;
			// Along u from low to high, across at v; turned into x/y below.
			Real lo = useVertical ? ey0 : ex0, hi = useVertical ? ey1 : ex1;
			Real acrossLo = useVertical ? ex0 : ey0, acrossHi = useVertical ? ex1 : ey1;
			Real span = acrossHi - acrossLo;
			#define ALLEY_PT(u, v) (useVertical ? makePt((v), (u)) : makePt((u), (v)))
			Real v = (Real)floor(m_rnd.real(acrossLo + span * 0.3f, acrossHi - span * 0.3f) + 0.5f);
			if (shape <= 2) {
				addAlleyPiece(ALLEY_PT(lo, v), ALLEY_PT(hi, v), true, false);
			} else if (shape <= 4) {
				// T: the straight alley, and a branch to one of the other streets.
				Int toSide = m_rnd.chance(50) ? 0 : 1;
				Bool branchRoad = useVertical ? road[toSide ? 1 : 3] : road[toSide ? 2 : 0];
				Real u = (Real)floor(m_rnd.real(lo + (hi - lo) * 0.3f, hi - (hi - lo) * 0.3f) + 0.5f);
				addAlleyPiece(ALLEY_PT(lo, v), ALLEY_PT(u, v), true, false);
				addAlleyPiece(ALLEY_PT(u, v), ALLEY_PT(hi, v), true, false);
				if (branchRoad) addAlleyPiece(ALLEY_PT(u, v), ALLEY_PT(u, toSide ? acrossHi : acrossLo), true, false);
			} else if (shape <= 8) {
				// Diagonal from street to street, with a middle point.
				Real vb = m_rnd.chance(50) ? acrossLo + span * m_rnd.real(0.1f, 0.3f) : acrossHi - span * m_rnd.real(0.1f, 0.3f);
				Real va = acrossLo + acrossHi - vb;
				Real t = m_rnd.real(0.35f, 0.65f);
				CityPt a = ALLEY_PT(lo, va), e = ALLEY_PT(hi, vb);
				CityPt mid = makePt(a.x + (e.x - a.x) * t, a.y + (e.y - a.y) * t);
				addAlleyPiece(mid, a, false, true);
				addAlleyPiece(mid, e, false, true);
			} else {
				// Straight in from one street, then diagonal to the other.
				Real u = lo + (hi - lo) * m_rnd.real(0.3f, 0.5f);
				Real vb = m_rnd.chance(50) ? acrossLo + span * 0.15f : acrossHi - span * 0.15f;
				CityPt turn = ALLEY_PT(u, v);
				addAlleyPiece(turn, ALLEY_PT(lo, v), true, false);
				addAlleyPiece(turn, ALLEY_PT(hi, vb), false, true);
			}
			#undef ALLEY_PT
			return;
		}
		// L: from the south or north street to the west or east street, around a corner.
		Int fromSide = road[0] && road[2] ? (m_rnd.chance(50) ? 0 : 2) : (road[0] ? 0 : (road[2] ? 2 : -1));
		Int toSide = road[1] && road[3] ? (m_rnd.chance(50) ? 1 : 3) : (road[1] ? 1 : (road[3] ? 3 : -1));
		if (fromSide < 0 || toSide < 0) continue;
		Real cx = (Real)floor(m_rnd.real(ex0 + w * 0.3f, ex1 - w * 0.3f) + 0.5f);
		Real cy = (Real)floor(m_rnd.real(ey0 + h * 0.3f, ey1 - h * 0.3f) + 0.5f);
		CityPt corner = makePt(cx, cy);
		addAlleyPiece(makePt(cx, fromSide == 0 ? ey0 : ey1), corner, true, false);
		addAlleyPiece(corner, makePt(toSide == 1 ? ex1 : ex0, cy), true, false);
		return;
	}
}

/// A parking block: rows of parking lines along the longest side of the lot, nothing else.
void CityGenerator::doParking(const std::vector<CityPt> &lot)
{
	const Int n = (Int)lot.size();
	std::vector<Real> margin(n, m_parkingHalf + 8.0f);
	std::vector<CityPt> area;
	if (!insetPoly(lot, &margin[0], &area)) return;
	Real dx = 1, dy = 0, longest = 0;
	Int k;
	for (k = 0; k < n; k++) {
		CityPt a;
		Real sx, sy, len;
		polySide(lot, k, &a, &sx, &sy, &len);
		if (len > longest) {
			longest = len;
			dx = sx;
			dy = sy;
		}
	}
	Real nx = -dy, ny = dx;
	Real lo = 1e9f, hi = -1e9f;
	for (k = 0; k < (Int)area.size(); k++) {
		Real v = area[k].x * nx + area[k].y * ny;
		lo = min(lo, v);
		hi = max(hi, v);
	}
	Real spacing = m_parkingHalf * 2.0f + 40.0f;
	Int rows = (Int)((hi - lo) / spacing) + 1;
	Real step = rows > 1 ? (hi - lo) / (rows - 1) : 0;
	for (Int r = 0; r < rows; r++) {
		Real v = rows > 1 ? lo + step * r : (lo + hi) / 2;
		// The row's line, cut to the area: o + d*t for t0 <= t <= t1.
		CityPt o = makePt(nx * v, ny * v);
		Real t0 = -1e9f, t1 = 1e9f;
		for (k = 0; k < (Int)area.size(); k++) {
			const CityPt &a = area[k];
			const CityPt &b = area[(k + 1) % area.size()];
			Real c0 = (b.x - a.x) * (o.y - a.y) - (b.y - a.y) * (o.x - a.x);
			Real c1 = (b.x - a.x) * dy - (b.y - a.y) * dx;
			Real len = distance(a, b);
			if (len < 0.01f) continue;
			if ((Real)fabs(c1) < 1e-4f * len) {
				if (c0 < -0.05f * len) t1 = t0 - 1;	// outside a side it runs along
			} else if (c1 > 0) {
				t0 = max(t0, -c0 / c1);
			} else {
				t1 = min(t1, -c0 / c1);
			}
		}
		if (t1 - t0 < 30.0f) continue;
		CityPt a = makePt(o.x + dx * t0, o.y + dy * t0);
		CityPt e = makePt(o.x + dx * t1, o.y + dy * t1);
		if (addRoad(m_s.parkingRoad, a, e, false, FLAG_ROAD_CORNER_TIGHT, FLAG_ROAD_CORNER_TIGHT)) {
			m_obstacles.push_back(makeBox((a.x + e.x) / 2, (a.y + e.y) / 2, (Real)atan2(dy, dx), (t1 - t0) / 2, m_parkingHalf + 2.0f));
		}
	}
}

/// The box around all the pieces of a landmark, from its middle: center and half sizes.
static void landmarkBounds(const CityLandmark &lm, Real *cx, Real *cy, Real *hx, Real *hy)
{
	Real x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
	for (size_t i = 0; i < lm.pieces.size(); i++) {
		Real px, py;
		thingSize(lm.pieces[i].thing, &px, &py);
		CityBox box = makeBox(lm.pieces[i].x, lm.pieces[i].y, lm.pieces[i].angle, px, py);
		Real ex = boxExtent(box, 1, 0), ey = boxExtent(box, 0, 1);
		x0 = min(x0, box.cx - ex);
		x1 = max(x1, box.cx + ex);
		y0 = min(y0, box.cy - ey);
		y1 = max(y1, box.cy + ey);
	}
	*cx = (x0 + x1) / 2;
	*cy = (y0 + y1) / 2;
	*hx = (x1 - x0) / 2;
	*hy = (y1 - y0) / 2;
}

/// A landmark of the set in the middle of the lot, along its longest side, if one fits and is
/// not in the town yet. Landmarks % is the chance once one fits.
Bool CityGenerator::placeLandmark(const std::vector<CityPt> &lot)
{
	if (m_s.landmarks <= 0 || m_set->landmarks.empty()) return false;
	// The middle of the lot and the direction of its longest side.
	Real area = 0, mx = 0, my = 0, longest = 0, dir = 0;
	const Int n = (Int)lot.size();
	Int k;
	for (k = 0; k < n; k++) {
		const CityPt &a = lot[k];
		const CityPt &b = lot[(k + 1) % n];
		Real c = a.x * b.y - b.x * a.y;
		area += c;
		mx += (a.x + b.x) * c;
		my += (a.y + b.y) * c;
		Real len = distance(a, b);
		if (len > longest) {
			longest = len;
			dir = (Real)atan2(b.y - a.y, b.x - a.x);
		}
	}
	if (area < 1.0f) return false;
	mx /= 3 * area;
	my /= 3 * area;

	// The landmarks that fit, in one of the four turns along the longest side.
	std::vector<Int> fits;
	std::vector<Real> turns;
	Int total = 0;
	for (size_t i = 0; i < m_set->landmarks.size(); i++) {
		if (m_usedLandmark[i]) continue;
		const CityLandmark &lm = m_set->landmarks[i];
		Real ox, oy, hx, hy;
		landmarkBounds(lm, &ox, &oy, &hx, &hy);
		Int first = m_rnd.range(0, 3);
		for (Int t = 0; t < 4; t++) {
			Real turn = dir + PI / 2 * ((first + t) % 4);
			Real c = (Real)cos(turn), s = (Real)sin(turn);
			CityBox box = makeBox(mx + c*ox - s*oy, my + s*ox + c*oy, turn, hx, hy);
			Real xs[4], ys[4];
			boxCorners(box, xs, ys);
			Bool ok = groundIsFree(box.cx, box.cy) && !polyCornerInBox(box, lot);
			for (Int q = 0; ok && q < 4; q++) {
				if (!insidePoly(lot, xs[q], ys[q], 0) || !groundIsFree(xs[q], ys[q])) ok = false;
			}
			for (size_t o = 0; ok && o < m_obstacles.size(); o++) {
				if (boxesOverlap(box, m_obstacles[o], 2.0f)) ok = false;
			}
			if (ok) {
				fits.push_back((Int)i);
				turns.push_back(turn);
				total += lm.weight;
				break;
			}
		}
	}
	if (fits.empty() || !m_rnd.chance(m_s.landmarks)) return false;

	Int r = m_rnd.range(0, total - 1), pickIndex = 0;
	for (k = 0; k < (Int)fits.size(); k++) {
		r -= m_set->landmarks[fits[k]].weight;
		if (r < 0) {
			pickIndex = k;
			break;
		}
	}
	const CityLandmark &lm = m_set->landmarks[fits[pickIndex]];
	Real turn = turns[pickIndex];
	Real c = (Real)cos(turn), s = (Real)sin(turn);
	for (size_t p = 0; p < lm.pieces.size(); p++) {
		const CityPiece &piece = lm.pieces[p];
		addThing(piece.thing, mx + c*piece.x - s*piece.y, my + s*piece.x + c*piece.y, turn + piece.angle);
	}
	Real ox, oy, hx, hy;
	landmarkBounds(lm, &ox, &oy, &hx, &hy);
	CityBox box = makeBox(mx + c*ox - s*oy, my + s*ox + c*oy, turn, hx, hy);
	m_obstacles.push_back(box);
	m_buildings.push_back(box);	// its ground is levelled too
	m_usedLandmark[fits[pickIndex]] = true;
	m_numLandmarks++;
	return true;
}

/// A wall, gate or corner piece; it is an obstacle for what comes after.
void CityGenerator::addPiece(const ThingTemplate *thing, Real x, Real y, Real angle)
{
	Real hx, hy;
	thingSize(thing, &hx, &hy);
	if (!groundIsFree(x, y)) return;
	addThing(thing, x, y, angle);
	m_obstacles.push_back(makeBox(x, y, angle, hx, hy));
	m_numProps++;
}

/// Wall pieces side by side along a + d*t, from t0 to t1, the ends touching t0 and t1.
void CityGenerator::wallRun(const CityPt &a, Real dx, Real dy, Real t0, Real t1)
{
	Real len = t1 - t0;
	Real piece = m_set->wallLength;
	if (len < piece * 0.3f) return;
	Int count = max(1, (Int)ceil(len / piece - 0.05f));
	Real angle = (Real)atan2(dy, dx) + m_set->wallAngle;
	for (Int i = 0; i < count; i++) {
		Real t = count > 1 ? t0 + piece / 2 + (len - piece) * i / (count - 1) : (t0 + t1) / 2;
		if (count > 1 && len < piece) t = (t0 + t1) / 2;
		const CityItem *item = pick(m_set->walls);
		addPiece(item->thing, a.x + dx*t, a.y + dy*t, angle + item->angle);
	}
}

/// A wall around the lot, as in the USA02 market: corner pieces at the corners, gates in the
/// middle of the two shortest sides along a street. Without gate pieces the gate is an opening one
/// wall piece wide, as in the fences of CHI02. *inner is what is left inside the wall.
Bool CityGenerator::doWall(const std::vector<CityPt> &lot, const CityPoly &b, std::vector<CityPt> *inner)
{
	const Int n = (Int)lot.size();
	std::vector<Real> in(n, m_set->wallLength * 0.5f + 6.0f);
	if (!insetPoly(lot, &in[0], inner) || polyArea(*inner) < 2000.0f) return false;
	// The gates: the two shortest street sides long enough for one.
	Real gateHalf = m_set->wallLength * 0.5f;
	if (!m_set->gates.empty()) {
		Real hx, hy;
		thingSize(m_set->gates[0].thing, &hx, &hy);
		gateHalf = hx;
	}
	std::vector<Bool> gate(n, false);
	Int k;
	for (Int g = 0; g < 2 && gateHalf > 0; g++) {
		Int best = -1;
		Real bestLen = 1e9f;
		for (k = 0; k < n; k++) {
			Real len = distance(lot[k], lot[(k + 1) % n]);
			if (gate[k] || !b.road[k] || len < 2 * gateHalf + 2 * m_set->wallLength + 10.0f) continue;
			if (len < bestLen) {
				bestLen = len;
				best = k;
			}
		}
		if (best >= 0) gate[best] = true;
	}
	for (k = 0; k < n; k++) {
		CityPt a;
		Real dx, dy, len;
		polySide(lot, k, &a, &dx, &dy, &len);
		if (len < 1.0f) continue;
		if (!m_set->corners.empty()) {
			const CityItem *item = pick(m_set->corners);
			addPiece(item->thing, a.x, a.y, (Real)atan2(dy, dx) + m_set->wallAngle + item->angle);
		}
		// As in USA02: the wall pieces start a little under the corner piece, and run moved out by
		// WallOffset from the corners.
		Real end = m_set->corners.empty() ? 0.0f : -3.0f;
		a.x += dy * m_set->wallOffset;
		a.y -= dx * m_set->wallOffset;
		if (gate[k]) {
			Real mid = len / 2;
			if (!m_set->gates.empty()) {
				const CityItem *item = pick(m_set->gates);
				addPiece(item->thing, a.x + dx*mid, a.y + dy*mid, (Real)atan2(dy, dx) + m_set->wallAngle + item->angle);
			}
			wallRun(a, dx, dy, end, mid - gateHalf);
			wallRun(a, dx, dy, mid + gateHalf, len - end);
		} else {
			wallRun(a, dx, dy, end, len - end);
		}
	}
	return true;
}

/// A market inside a wall: stalls, carts and crates in rows along the wall, facing the lane in
/// the middle.
void CityGenerator::doMarket(const std::vector<CityPt> &lot)
{
	const Int n = (Int)lot.size();
	for (Int side = 0; side < n; side++) {
		CityPt start;
		Real dx, dy, len;
		polySide(lot, side, &start, &dx, &dy, &len);
		if (len < 20.0f) continue;
		Real nx = -dy, ny = dx;	// inside
		Real faceIn = (Real)atan2(ny, nx);
		Real t = m_rnd.real(0, 8.0f);
		while (t < len - 8.0f) {
			const CityItem *item = pick(m_set->market);
			Real hx, hy;
			thingSize(item->thing, &hx, &hy);
			Real angle = faceIn + item->angle + m_rnd.real(-0.3f, 0.3f);
			CityBox box = makeBox(0, 0, angle, hx, hy);
			Real along = boxExtent(box, dx, dy), deep = boxExtent(box, nx, ny);
			if (t + 2*along > len) break;
			if (m_rnd.chance(85)) {
				box.cx = start.x + dx*(t + along) + nx*(deep + 2.0f);
				box.cy = start.y + dy*(t + along) + ny*(deep + 2.0f);
				Real xs[4], ys[4];
				boxCorners(box, xs, ys);
				Bool ok = groundIsFree(box.cx, box.cy) && !polyCornerInBox(box, lot);
				for (Int c = 0; ok && c < 4; c++) {
					if (!insidePoly(lot, xs[c], ys[c], 1.0f)) ok = false;
				}
				for (size_t o = 0; ok && o < m_obstacles.size(); o++) {
					if (boxesOverlap(box, m_obstacles[o], 2.0f)) ok = false;
				}
				if (ok) {
					addThing(item->thing, box.cx, box.cy, angle);
					m_obstacles.push_back(box);
					m_numProps++;
				}
			}
			t += 2*along + m_rnd.real(3.0f, 14.0f);
		}
	}
}

/// Parked cars on the road, on the block's side, the curb on their right.
void CityGenerator::doCars(const CityPoly &b, Int side)
{
	if (m_s.cars <= 0 || m_set->cars.empty()) return;
	Real half = m_half[b.road[side]];
	Real t = 0, len = 0, dx = 0, dy = 0;
	CityPt a, e;
	Bool first = true;
	for (;;) {
		const CityItem *item = pick(m_set->cars);
		Real hx, hy;
		thingSize(item->thing, &hx, &hy);
		Real off = half - 4.0f;	// as parked by hand: 21 from the middle of a FourLane
		if (off < hy) return;	// too narrow to park
		if (first) {
			sideLine(b, side, off, 6.0f, &a, &e);
			len = distance(a, e);
			if (len < 1.0f) return;
			dx = (e.x - a.x) / len;
			dy = (e.y - a.y) / len;
			first = false;
		}
		if (t + 2*hx > len) return;
		if (m_rnd.chance(m_s.cars)) {
			Real x = a.x + dx*(t + hx), y = a.y + dy*(t + hx);
			Real heading = (Real)atan2(-dy, -dx) + item->angle;
			CityBox box = makeBox(x, y, heading, hx, hy);
			Bool free = groundIsFree(x, y);
			for (size_t i = 0; free && i < m_obstacles.size(); i++) {
				if (boxesOverlap(box, m_obstacles[i], 1.0f)) free = false;
			}
			if (free) {
				addThing(item->thing, x, y, heading);
				m_obstacles.push_back(box);
				m_numProps++;
			}
		}
		t += 2*hx + 8.0f;
	}
}

/// Street lights on the middle of the sidewalk, facing the road, at least one per side.
void CityGenerator::doLights(const CityPoly &b, Int side)
{
	if (m_s.lights <= 0 || m_set->lights.empty()) return;
	Real half = m_half[b.road[side]];
	Real offset = m_walkWidth > 0 ? half + m_walkMid : half + 4.0f;
	CityPt a, e;
	sideLine(b, side, offset, 2.0f, &a, &e);
	Real len = distance(a, e);
	if (len < 10.0f) return;
	Real dx = (e.x - a.x) / len, dy = (e.y - a.y) / len;
	Real spacing = 60.0f * 100.0f / m_s.lights;
	Int count = (Int)(len / spacing);
	if (count < 1 && m_s.lights >= 30) count = 1;
	Real faceRoad = (Real)atan2(-dx, dy) + m_set->lightAngle;
	for (Int i = 0; i < count; i++) {
		Real t = (i + 0.5f) * len / count;
		placeProp(m_set->lights, a.x + dx*t, a.y + dy*t, faceRoad, false);
	}
}

/// Buildings side by side along one street side of the lot, their front to the street.
void CityGenerator::doBuildings(const std::vector<CityPt> &lot, const CityPoly &b, Int side)
{
	if (m_set->buildings.empty()) return;
	CityPt start;
	Real dx, dy, len;
	polySide(lot, side, &start, &dx, &dy, &len);
	Real nx = -dy, ny = dx;	// inside
	Real faceRoad = (Real)atan2(-ny, -nx) + m_set->buildingAngle;
	Real gap = m_s.buildingGap;
	Real t = 0;
	while (t < len - 10.0f) {
		const CityItem *item = NULL;
		CityBox box;
		Real along = 0, deep = 0, angle = 0;
		for (Int tries = 0; tries < 6 && item == NULL; tries++) {
			const CityItem *cand = pick(m_set->buildings);
			Real hx, hy;
			thingSize(cand->thing, &hx, &hy);
			angle = faceRoad + cand->angle;
			box = makeBox(0, 0, angle, hx, hy);
			along = boxExtent(box, dx, dy);
			deep = boxExtent(box, nx, ny);
			if (t + 2*along <= len) item = cand;
		}
		if (item == NULL) break;
		if (!m_rnd.chance(m_s.buildingFill)) {
			t += 2*along + gap;	// an empty lot
			continue;
		}
		box.cx = start.x + dx*(t + along) + nx*deep;
		box.cy = start.y + dy*(t + along) + ny*deep;
		Real xs[4], ys[4];
		boxCorners(box, xs, ys);
		Bool ok = groundIsFree(box.cx, box.cy) && !polyCornerInBox(box, lot);
		for (Int c = 0; ok && c < 4; c++) {
			if (!insidePoly(lot, xs[c], ys[c], 1.0f) || !groundIsFree(xs[c], ys[c])) ok = false;
		}
		for (size_t i = 0; ok && i < m_obstacles.size(); i++) {
			if (boxesOverlap(box, m_obstacles[i], gap)) ok = false;
		}
		if (!ok) {
			t += 12.0f;
			continue;
		}
		addThing(item->thing, box.cx, box.cy, angle);
		m_obstacles.push_back(box);
		m_buildings.push_back(box);
		m_numBuildings++;
		t += 2*along + gap;
	}
}

/// Levels the ground under each building to its average height.
void CityGenerator::flatten(CWorldBuilderDoc *pDoc, WorldHeightMapEdit *pMap)
{
	for (size_t i = 0; i < m_buildings.size(); i++) {
		const CityBox &b = m_buildings[i];
		std::vector<CPoint> cells;
		Real r = b.reach + MAP_XY_FACTOR;
		for (Real x = b.cx - r; x <= b.cx + r; x += MAP_XY_FACTOR) {
			for (Real y = b.cy - r; y <= b.cy + r; y += MAP_XY_FACTOR) {
				if (!pointInBox(b, x, y, MAP_XY_FACTOR)) continue;
				Coord3D pt;
				pt.x = x + MAP_XY_FACTOR/2;
				pt.y = y + MAP_XY_FACTOR/2;
				pt.z = 0;
				CPoint ndx;
				if (pDoc->getCellIndexFromCoord(pt, &ndx)) cells.push_back(ndx);
			}
		}
		if (cells.empty()) continue;
		Int total = 0;
		for (size_t c = 0; c < cells.size(); c++) total += pMap->getHeight(cells[c].x, cells[c].y);
		Int height = (total + (Int)cells.size() / 2) / (Int)cells.size();
		for (size_t d = 0; d < cells.size(); d++) pMap->setHeight(cells[d].x, cells[d].y, height);
	}
}

//-------------------------------------------------------------------------------------------------
// The tool
//-------------------------------------------------------------------------------------------------

CityTool::CityTool(void) :
	Tool(ID_CITY_TOOL, IDC_POINTER),
	m_dragging(false)
{
}

CityTool::~CityTool(void)
{
}

void CityTool::activate()
{
	Tool::activate();
	CMainFrame::GetMainFrame()->showOptionsDialog(IDD_CITY_OPTIONS);
	DrawObject::setDoBrushFeedback(false);
	m_active = true;
}

void CityTool::deactivate()
{
	m_active = false;
	m_dragging = false;
	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	if (pDoc) pDoc->updateAllViews();
}

Bool CityTool::getBox(Real *x0, Real *y0, Real *x1, Real *y1)
{
	if (!m_active || !m_haveBox || m_boxDoc != CWorldBuilderDoc::GetActiveDoc()) return false;
	*x0 = m_boxX0;
	*y0 = m_boxY0;
	*x1 = m_boxX1;
	*y1 = m_boxY1;
	return true;
}

void CityTool::setBox(const Coord3D &a, const Coord3D &b, CWorldBuilderDoc *pDoc)
{
	// Whole cells, so the box lines up with the grid.
	m_boxX0 = (Real)floor(min(a.x, b.x) / MAP_XY_FACTOR + 0.5f) * MAP_XY_FACTOR;
	m_boxY0 = (Real)floor(min(a.y, b.y) / MAP_XY_FACTOR + 0.5f) * MAP_XY_FACTOR;
	m_boxX1 = (Real)floor(max(a.x, b.x) / MAP_XY_FACTOR + 0.5f) * MAP_XY_FACTOR;
	m_boxY1 = (Real)floor(max(a.y, b.y) / MAP_XY_FACTOR + 0.5f) * MAP_XY_FACTOR;
	m_boxDoc = pDoc;
	m_haveBox = true;
	CString text;
	text.Format("Box %d x %d.", (Int)(m_boxX1 - m_boxX0), (Int)(m_boxY1 - m_boxY0));
	CityOptions::setStatus(text);
	pDoc->updateAllViews();
}

void CityTool::mouseDown(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc)
{
	if (m != TRACK_L) return;
	Coord3D cpt;
	pView->viewToDocCoords(viewPt, &cpt);
	m_dragStart = cpt;
	m_dragging = true;
	setBox(cpt, cpt, pDoc);
}

void CityTool::mouseMoved(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc)
{
	if (m != TRACK_L || !m_dragging) return;
	Coord3D cpt;
	pView->viewToDocCoords(viewPt, &cpt);
	setBox(m_dragStart, cpt, pDoc);
}

void CityTool::mouseUp(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc)
{
	if (m != TRACK_L || !m_dragging) return;
	m_dragging = false;
	Coord3D cpt;
	pView->viewToDocCoords(viewPt, &cpt);
	setBox(m_dragStart, cpt, pDoc);
}

Bool CityTool::checkBox(CWorldBuilderDoc *pDoc)
{
	return m_haveBox && m_boxDoc == pDoc && m_boxX1 - m_boxX0 >= MAP_XY_FACTOR && m_boxY1 - m_boxY0 >= MAP_XY_FACTOR;
}

void CityTool::generate(Bool regenerate)
{
	run(regenerate, true);
}

void CityTool::clear(void)
{
	run(true, false);
}

void CityTool::run(Bool deleteOld, Bool makeNew)
{
	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	if (pDoc == NULL) return;
	if (!checkBox(pDoc)) {
		CityOptions::setStatus("Drag a box in the 3D view first.");
		return;
	}

	loadEntries(pDoc);
	PointerTool::clearSelection();

	// What the tool made before, in the box: selected, so DeleteObjectUndoable takes it.
	Int numOld = 0;
	if (deleteOld) {
		for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
			if (obj->isWaypoint()) continue;
			const Coord3D *loc = obj->getLocation();
			if (loc->x < m_boxX0 - 1 || loc->x > m_boxX1 + 1 || loc->y < m_boxY0 - 1 || loc->y > m_boxY1 + 1) continue;
			if (isMadeByTool(obj)) {
				obj->setSelected(true);
				numOld++;
			}
		}
	}

	CitySettings settings;
	CityOptions::getSettings(&settings);
	CityGenerator gen(settings, CityOptions::getCurrentSet(), m_boxX0, m_boxY0, m_boxX1, m_boxY1);
	if (makeNew) {
		AsciiString error;
		if (!gen.init(&error)) {
			PointerTool::clearSelection();
			CityOptions::setStatus(error.str());
			return;
		}
		gen.addObstacles();
		gen.build();
	}
	if (numOld == 0 && gen.m_head == NULL) {
		PointerTool::clearSelection();
		CityOptions::setStatus(makeNew ? "Nothing fits in the box." : "The tool made nothing in the box.");
		return;
	}
	if (gen.m_numObjects > MAX_OBJECTS_WITHOUT_ASKING) {
		CString text;
		text.Format("This makes %d objects (road points included). Go on?", gen.m_numObjects);
		if (AfxMessageBox(text, MB_YESNO | MB_ICONQUESTION) != IDYES) {
			PointerTool::clearSelection();
			CityOptions::setStatus("Canceled.");
			return;
		}
	}

	// One undo step: delete the old town, add the new one, level the ground.
	MultipleUndoable *pUndo = new MultipleUndoable;
	if (makeNew && settings.flatten && !gen.m_buildings.empty()) {
		WorldHeightMapEdit *pMap = pDoc->GetHeightMap()->duplicate();
		gen.flatten(pDoc, pMap);
		IRegion2D partialRange = {0,0,0,0};
		pDoc->updateHeightMap(pMap, false, partialRange);
		WBDocUndoable *pHeights = new WBDocUndoable(pDoc, pMap);
		pUndo->addUndoable(pHeights);
		REF_PTR_RELEASE(pHeights);
		REF_PTR_RELEASE(pMap);
	}
	if (gen.m_head) {
		AddObjectUndoable *pAdd = new AddObjectUndoable(pDoc, gen.takeObjects());
		pUndo->addUndoable(pAdd);
		REF_PTR_RELEASE(pAdd);
	}
	if (numOld > 0) {
		DeleteObjectUndoable *pDelete = new DeleteObjectUndoable(pDoc);	// takes the selection now
		pUndo->addUndoable(pDelete);
		REF_PTR_RELEASE(pDelete);
	}
	pDoc->AddAndDoUndoable(pUndo);
	REF_PTR_RELEASE(pUndo);
	PointerTool::clearSelection();

	// Old entries stay listed, so an undo of this brings back objects Regenerate still knows.
	s_entries.insert(s_entries.end(), gen.m_made.begin(), gen.m_made.end());
	saveEntries();

	CString text;
	if (makeNew) {
		text.Format("%d buildings, %d landmarks, %d road pieces, %d props.", gen.m_numBuildings, gen.m_numLandmarks, gen.m_numRoadPieces, gen.m_numProps);
		if (numOld > 0) {
			CString more;
			more.Format(" Deleted %d old objects.", numOld);
			text += more;
		}
	} else {
		text.Format("Deleted %d objects.", numOld);
	}
	if (s_entriesPath.isEmpty()) {
		text += " Save the map to keep the list of what the tool made.";
	}
	CityOptions::setStatus(text);
	pDoc->updateAllViews();
}
