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

// TileTool.cpp
// Texture tiling tool for worldbuilder.
// Author: John Ahlquist, April 2001

#include "StdAfx.h" 
#include "resource.h"

#include "TileTool.h"
#include "CUndoable.h"
#include "MainFrm.h"
#include "WHeightMapEdit.h"
#include "TerrainCopy.h"
#include "WorldBuilderDoc.h"
#include "WorldBuilderView.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "BrushTool.h"
#include "DrawObject.h"
// #include "W3DDevice/GameClient/W3DCustomEdging.h"
//
// TileTool class.
//

static Int s_paintDensity = 60; // percent, for scatter mode
static Int s_numLostBlends = 0; // blends of the last paste that did not fit, for the message in mouseUp

/// Constructor
TileTool::TileTool(void) :
	Tool(ID_TILE_TOOL, IDC_TILE_CURSOR)
{
	m_htMapEditCopy = NULL;
}
	
/// Destructor
TileTool::~TileTool(void) 
{
	REF_PTR_RELEASE(m_htMapEditCopy);
}

/// Shows the terrain materials options panel.
void TileTool::activate() 
{
	CMainFrame::GetMainFrame()->showOptionsDialog(IDD_TERRAIN_MATERIAL);
	TerrainMaterial::setToolOptions(true);
	DrawObject::setDoBrushFeedback(true);
	DrawObject::setBrushFeedbackParms(true, 1, 0);
}


void TileTool::deactivate() 
{
	DrawObject::m_terrainPasteFeedback = false;
}
void TileTool::clearCopiedTiles() {
	TerrainCopy::clear();
}

/// Shows where the copied area will land, or the area to copy if the normal brush feedback can't show it.
Bool TileTool::updateCopyPreview(Coord3D cpt, CWorldBuilderDoc *pDoc)
{
	DrawObject::m_terrainPasteFeedback = false;

	Int size;
	Bool useCopiedHeights = false;
	if (TerrainMaterial::isCopyApplyMode()) {
		if (TerrainCopy::isEmpty()) return false;
		size = TerrainCopy::getSize();
		useCopiedHeights = TerrainMaterial::isCopyTerrainMode();
	} else if (TerrainMaterial::isCopySelectMode()) {
		size = getWidth();
		if (size <= TerrainCopy::MAX_PREVIEW_QUADS) return false;
	} else {
		return false;
	}

	CPoint ndx;
	getCenterIndex(&cpt, size, &ndx, pDoc);
	DrawObject::m_terrainPasteOrigin.x = TerrainCopy::getOrigin(ndx.x, size);
	DrawObject::m_terrainPasteOrigin.y = TerrainCopy::getOrigin(ndx.y, size);
	DrawObject::m_terrainPasteSize = size;
	DrawObject::m_terrainPasteUseCopiedHeights = useCopiedHeights;
	DrawObject::m_terrainPasteFeedbackRotation = TerrainMaterial::getCopyRotation();
	DrawObject::m_terrainPasteFeedbackFlip = TerrainMaterial::isCopyFlip();
	DrawObject::m_terrainPasteFeedback = true;
	return true;
}

/// Pastes the copied area into m_htMapEditCopy. mouseUp makes it an undo step.
void TileTool::pasteCopiedArea(Coord3D cpt, WbView* pView, CWorldBuilderDoc *pDoc)
{
	REF_PTR_RELEASE(m_htMapEditCopy);
	s_numLostBlends = 0;
	if (TerrainCopy::isEmpty()) {
		::MessageBeep(MB_ICONQUESTION);
		return;
	}

	WorldHeightMapEdit *pBefore = pDoc->GetHeightMap();
	m_htMapEditCopy = pBefore->duplicate();
	if (m_htMapEditCopy == NULL) return;

	const Int size = TerrainCopy::getSize();
	const Int rotation = TerrainMaterial::getCopyRotation();
	const Bool flip = TerrainMaterial::isCopyFlip();
	CPoint ndx;
	getCenterIndex(&cpt, size, &ndx, pDoc);
	const Int originX = TerrainCopy::getOrigin(ndx.x, size);
	const Int originY = TerrainCopy::getOrigin(ndx.y, size);

	Bool fullUpdate = false;
	if (TerrainMaterial::isCopyTextureMode()) {
		if (!TerrainCopy::prepareTextures(m_htMapEditCopy, &fullUpdate)) {
			REF_PTR_RELEASE(m_htMapEditCopy);
			// The tiles are shared between the copies of the map, so put them back in place.
			pBefore->resetResources();
			pBefore->getTerrainTexture();
			IRegion2D all = {0,0,0,0};
			pDoc->updateHeightMap(pBefore, false, all);
			AfxMessageBox(_T("Cannot paste: the copied textures do not fit on this map together with the textures it already has."), MB_OK | MB_ICONWARNING);
			return;
		}
		s_numLostBlends = TerrainCopy::pasteTextures(m_htMapEditCopy, pBefore, originX, originY, rotation, flip);
	}
	if (TerrainMaterial::isCopyTerrainMode()) {
		TerrainCopy::pasteHeights(m_htMapEditCopy, originX, originY, rotation, flip, BigTileTool::getCurrentHeight(), TerrainMaterial::isRaiseOnly());
	}

	// One more cell on each side, they share height points and blends with the area.
	IRegion2D region;
	region.lo.x = max(originX-1, 0);
	region.lo.y = max(originY-1, 0);
	region.hi.x = min(originX+size+1, m_htMapEditCopy->getXExtent());
	region.hi.y = min(originY+size+1, m_htMapEditCopy->getYExtent());
	pDoc->updateHeightMap(m_htMapEditCopy, !fullUpdate, region);
	pView->UpdateWindow();
}

// ── Add this helper above all paint functions ──────────────────────────────
static bool shouldPaintCell(WorldHeightMapEdit* map,
                             int x, int y,
                             int texClass, int boundaryTexClass)
{
    if (!BigTileTool::getEnableNoMixing()) return true;
    Int existing = map->getTextureClass(x, y, true);
    return (existing == boundaryTexClass || existing == texClass);
}

// ─────────────────────────────────────────────────────────────────────────
// Mode 1 — organic blob.
//
// Paints a roughly circular region using a "drunken walk" seeding approach:
// every cell inside the radius gets painted with probability that falls off
// smoothly from the centre.  The result looks hand-placed rather than
// perfectly circular.
// ─────────────────────────────────────────────────────────────────────────
static void paintBlobRegion(WorldHeightMapEdit* map,
                             Int cx, Int cy, Int radius,
                             Int texClass, Int boundaryTexClass = -1)
{
    if (radius < 1) radius = 1;
    Int mapW = map->getXExtent();
    Int mapH = map->getYExtent();

    for (Int dy = -radius; dy <= radius; ++dy) {
        for (Int dx = -radius; dx <= radius; ++dx) {
            Int x = cx + dx;
            Int y = cy + dy;
            if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

            float distSq = (float)(dx * dx + dy * dy) / (float)(radius * radius);
            if (distSq > 1.0f) continue;

            // ── no-mixing gate (snake logic) ──────────────────────────────
            if (BigTileTool::getEnableNoMixing() && boundaryTexClass != -1) {
                Int existing = map->getTextureClass(x, y, true);
                if (existing != boundaryTexClass && existing != texClass) continue;
            }
            // ─────────────────────────────────────────────────────────────

            float prob = 1.0f - (distSq * 0.75f);
            float r    = (float)(rand() % 1000) / 1000.0f;
            if (r < prob)
                map->setTileNdx(x, y, texClass, /*updateBlends=*/false);
        }
    }
}


// ─────────────────────────────────────────────────────────────────────────
// Mode 2 — checkerboard.
//
// Alternates between fg and bg texture based on (x + y) % 2.  Shift-click
// paints the inverse phase.  Useful for transition/dithering effects.
// ─────────────────────────────────────────────────────────────────────────
static void paintCheckerboard(WorldHeightMapEdit* map,
                               Int cx, Int cy, Int radius,
                               Int texClass)
{
    if (radius < 1) radius = 1;
    Int mapW = map->getXExtent();
    Int mapH = map->getYExtent();
    Int altClass = TerrainMaterial::getBgTexClass(); // even squares get bg

    for (Int dy = -radius; dy <= radius; ++dy) {
        for (Int dx = -radius; dx <= radius; ++dx) {
            Int x = cx + dx;
            Int y = cy + dy;
            if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

            float distSq = (float)(dx * dx + dy * dy) / (float)(radius * radius);
            if (distSq > 1.0f) continue;

            // checkerboard phase: fg on odd squares, bg on even
            Int phase = (x + y) & 1;
            Int paintClass = phase ? texClass : altClass;
            map->setTileNdx(x, y, paintClass, false);
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────
// Mode 3 — scatter / stipple.
//
// Paints random tiles within the brush circle at a given density percentage
// (0–100).  Each tile rolls independently, so strokes build up naturally
// with repeated passes.
// ─────────────────────────────────────────────────────────────────────────
static void paintScatter(WorldHeightMapEdit* map,
                          Int cx, Int cy, Int radius,
                          Int texClass, Int densityPct,
                          Int boundaryTexClass = -1)
{
    const float DENSITY_SCALE = 0.50f;
    if (radius < 1) radius = 1;
    if (densityPct <= 0)  return;
    if (densityPct > 100) densityPct = 100;

    Int mapW = map->getXExtent();
    Int mapH = map->getYExtent();

    for (Int dy = -radius; dy <= radius; ++dy) {
        for (Int dx = -radius; dx <= radius; ++dx) {
            Int x = cx + dx;
            Int y = cy + dy;
            if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

            float distSq = (float)(dx*dx + dy*dy) / (float)(radius*radius);
            if (distSq > 1.0f) continue;

            if (!shouldPaintCell(map, x, y, texClass, boundaryTexClass)) continue;  // <-- NEW

            int finalDensity = (int)(densityPct * DENSITY_SCALE);
            if ((rand() % 100) < finalDensity)
                map->setTileNdx(x, y, texClass, false);
        }
    }
}

// New helper — like paintBlobRegion but only paints cells whose current
// texture matches `boundaryTexClass`.  This stops the snake from leaking
// onto a third (unrelated) texture.
static void paintBlobRegionBounded(WorldHeightMapEdit* map,
                                    Int cx, Int cy, Int radius,
                                    Int texClass, Int boundaryTexClass)
{
    if (radius < 1) radius = 1;
    Int mapW = map->getXExtent();
    Int mapH = map->getYExtent();

    const Int   kMargin      = 2;
    const float kProbFalloff = 0.75f;
    const Int   kRandScale   = 1000;

    for (Int dy = -radius; dy <= radius; ++dy) {
        for (Int dx = -radius; dx <= radius; ++dx) {
            Int x = cx + dx;
            Int y = cy + dy;
            if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

            float distSq = (float)(dx * dx + dy * dy) / (float)(radius * radius);
            if (distSq > 1.0f) continue;

            Int existing = map->getTextureClass(x, y, true);
            if (existing != boundaryTexClass && existing != texClass) continue;

            bool nearForeign = false;
            for (Int ny = y - kMargin; ny <= y + kMargin && !nearForeign; ++ny) {
                for (Int nx = x - kMargin; nx <= x + kMargin && !nearForeign; ++nx) {
                    if (nx == x && ny == y) continue;
                    if (nx < 0 || ny < 0 || nx >= mapW || ny >= mapH) continue;
                    Int neighborClass = map->getTextureClass(nx, ny, true);
                    if (neighborClass != boundaryTexClass && neighborClass != texClass)
                        nearForeign = true;
                }
            }
            if (nearForeign) continue;

            float prob = 1.0f - (distSq * kProbFalloff);
            float r    = (float)(rand() % kRandScale) / (float)kRandScale;
            if (r < prob) {
                map->setTileNdx(x, y, texClass, /*updateBlends=*/false);
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────
// Mode 4 — snake / drunken walk.
//
// Walks a random path confined within SNAKE_MAX_WANDER tiles of the origin,
// stamping a rectangular brush at each step.
// ─────────────────────────────────────────────────────────────────────────

// ── Tweak these ───────────────────────────────────────────────────────────
static const int SNAKE_STEPS_PER_RADIUS  = 8;   // total walk steps = radius × this
static const int SNAKE_BRUSH_W_CELLS     = 1;   // stamp width  in cells (absolute, not half)
static const int SNAKE_BRUSH_H_CELLS     = 1;   // stamp height in cells (absolute, not half)
static const int SNAKE_DIR_COUNT         = 4;   // 4 = cardinal only, 8 = diagonal too
// ─────────────────────────────────────────────────────────────────────────

static void paintSnakeStamp(WorldHeightMapEdit* map,
                             int cx, int cy,
                             int texClass, int boundaryTexClass,
                             bool noMixing)
{
    Int mapW = map->getXExtent();
    Int mapH = map->getYExtent();

    for (int dy = 0; dy < SNAKE_BRUSH_H_CELLS; ++dy)
    {
        for (int dx = 0; dx < SNAKE_BRUSH_W_CELLS; ++dx)
        {
            int tx = cx + dx;
            int ty = cy + dy;
            if (tx < 0 || ty < 0 || tx >= mapW || ty >= mapH) continue;

            if (noMixing)
            {
                Int existing = map->getTextureClass(tx, ty, true);
                if (existing != boundaryTexClass && existing != texClass) continue;
            }

            map->setTileNdx(tx, ty, texClass, /*updateBlends=*/false);
        }
    }
}

static void paintSnake(WorldHeightMapEdit* map, int x, int y, int radius, int texClass)
{
    Int boundaryTexClass = map->getTextureClass(x, y, true);
    bool noMixing = BigTileTool::getEnableNoMixing();

    static const int dx8[8] = {  1, -1,  0,  0,  1, -1,  1, -1 };
    static const int dy8[8] = {  0,  0,  1, -1,  1,  1, -1, -1 };

    int cx = x;
    int cy = y;
    int steps = radius * SNAKE_STEPS_PER_RADIUS;

    for (int i = 0; i < steps; ++i)
    {
        paintSnakeStamp(map, cx, cy, texClass, boundaryTexClass, noMixing);

        int dir = rand() % SNAKE_DIR_COUNT;
        cx += dx8[dir];
        cy += dy8[dir];

        // Leash: keep the head within radius of the origin
        if (abs(cx - x) > radius) cx += (cx > x ? -1 : 1);
        if (abs(cy - y) > radius) cy += (cy > y ? -1 : 1);
    }
}

static void paintOctopus(WorldHeightMapEdit* map, int x, int y, int radius, int texClass)
{
    // ── sample boundary once at click origin (snake pattern) ──────────────
    Int boundaryTexClass = map->getTextureClass(x, y, true);
    // ─────────────────────────────────────────────────────────────────────

    int numArms = 8;
    int armLength = radius * 2;

    for (int arm = 0; arm < numArms; ++arm)
    {
        double angle = (2 * M_PI / numArms) * arm;
        int cx = x;
        int cy = y;

        for (int step = 0; step < armLength; ++step)
        {
            paintBlobRegion(map, cx, cy, 1, texClass, boundaryTexClass); // pass boundary

            cx += (int)(cos(angle) + ((rand() % 3) - 1) * 0.5);
            cy += (int)(sin(angle) + ((rand() % 3) - 1) * 0.5);
        }
    }
}

static void paintBlob2(WorldHeightMapEdit* map, int x, int y, int radius, int texClass)
{
    // ── sample boundary once at click origin (snake pattern) ──────────────
    Int boundaryTexClass = map->getTextureClass(x, y, true);
    // ─────────────────────────────────────────────────────────────────────

    int cx = x;
    int cy = y;
    int steps = radius * 5;

    for (int i = 0; i < steps; ++i)
    {
        paintBlobRegion(map, cx, cy, 1, texClass, boundaryTexClass); // pass boundary

        int dir = rand() % 8;
        switch (dir)
        {
            case 0: cx++; break;
            case 1: cx--; break;
            case 2: cy++; break;
            case 3: cy--; break;
            case 4: cx++; cy++; break;
            case 5: cx--; cy++; break;
            case 6: cx++; cy--; break;
            case 7: cx--; cy--; break;
        }

        if (abs(cx - x) > radius) cx += (cx > x ? -1 : 1);
        if (abs(cy - y) > radius) cy += (cy > y ? -1 : 1);
    }
}

static void paintCircle(WorldHeightMapEdit* map, int cx, int cy, int radius, int texClass)
{
	if (radius < 1) radius = 1;
	Int mapW = map->getXExtent();
	Int mapH = map->getYExtent();

	for (Int dy = -radius; dy <= radius; ++dy) {
		for (Int dx = -radius; dx <= radius; ++dx) {
			Int x = cx + dx;
			Int y = cy + dy;
			if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

			float distSq = (float)(dx * dx + dy * dy) / (float)(radius * radius);
			if (distSq > 1.0f) continue;

			map->setTileNdx(x, y, texClass, false);
		}
	}
}

static void paintRing(WorldHeightMapEdit* map, int cx, int cy, int radius, int texClass)
{
	if (radius < 1) radius = 1;
	Int mapW = map->getXExtent();
	Int mapH = map->getYExtent();

	int innerRadiusSq = (radius - 1) * (radius - 1);
	int outerRadiusSq = radius * radius;

	for (Int dy = -radius; dy <= radius; ++dy) {
		for (Int dx = -radius; dx <= radius; ++dx) {
			Int x = cx + dx;
			Int y = cy + dy;
			if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

			float distSq = dx * dx + dy * dy;
			if (distSq > outerRadiusSq || distSq < innerRadiusSq) continue;

			map->setTileNdx(x, y, texClass, false);
		}
	}
}

static void paintSquareBorder(WorldHeightMapEdit* map, int cx, int cy, int radius, int texClass)
{
	if (radius < 1) radius = 1;
	Int mapW = map->getXExtent();
	Int mapH = map->getYExtent();

	for (Int dy = -radius; dy <= radius; ++dy) {
		for (Int dx = -radius; dx <= radius; ++dx) {
			Int x = cx + dx;
			Int y = cy + dy;
			if (x < 0 || y < 0 || x >= mapW || y >= mapH) continue;

			if (abs(dx) == radius || abs(dy) == radius) {
				map->setTileNdx(x, y, texClass, false);
			}
		}
	}
}

Int TerrainMaterial::getPaintDensity()  { return s_paintDensity; }
void TerrainMaterial::setPaintDensity(Int d) {
    if (d < 0)   d = 0;
    if (d > 100) d = 100;
    s_paintDensity = d;
}

/// Common mouse down code for left and right clicks.
void TileTool::mouseDown(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc) 
{
    if (m != TRACK_L && m != TRACK_R) return; 
    Coord3D cpt;
    pView->viewToDocCoords(viewPt, &cpt);

    CPoint ndx;
    Int width = getWidth();
    pView->viewToDocCoords(viewPt, &cpt);
    getCenterIndex(&cpt, width, &ndx, pDoc);

	if (TerrainMaterial::isTogglePaintMode()) {
		Int radius = getWidth();
		Int texClass = TerrainMaterial::getFgTexClass();
		Bool shiftKey = (0x8000 & ::GetAsyncKeyState(VK_SHIFT)) != 0;
		if (shiftKey)
			texClass = TerrainMaterial::getBgTexClass();

		REF_PTR_RELEASE(m_htMapEditCopy);
		m_htMapEditCopy = pDoc->GetHeightMap()->duplicate();

		Int mode = TerrainMaterial::getPaintMode();

		// Build mirror centers — same logic as mouseMoved
		const Int mapW = m_htMapEditCopy->getXExtent();
		const Int mapH = m_htMapEditCopy->getYExtent();

		CPoint centers[4];
		Int centerCount = 0;
		centers[centerCount++] = ndx;

		// Disabled for now 
		// if (BigTileTool::getEnableMirror()) {
		// 	Int mx = (mapW - 1) - ndx.x;
		// 	Int my = (mapH - 1) - ndx.y;

		// 	if (BigTileTool::getMirrorX()) {
		// 		CPoint p; p.x = mx; p.y = ndx.y;
		// 		centers[centerCount++] = p;
		// 	}
		// 	if (BigTileTool::getMirrorY()) {
		// 		CPoint p; p.x = ndx.x; p.y = my;
		// 		centers[centerCount++] = p;
		// 	}
		// 	if (BigTileTool::getMirrorDiag() || (BigTileTool::getMirrorX() && BigTileTool::getMirrorY())) {
		// 		CPoint p; p.x = mx; p.y = my;
		// 		centers[centerCount++] = p;
		// 	}
		// }

		unsigned int shapeSeed = (unsigned int)(ndx.x * 73856093 ^ ndx.y * 19349663);

		// Paint all mirrored centers
		for (Int c = 0; c < centerCount; c++) {
			Int cx = centers[c].x;
			Int cy = centers[c].y;

			// if(BigTileTool::getEnableMirror()){
			// 	srand(shapeSeed); 
			// }

			Int boundaryTexClass = m_htMapEditCopy->getTextureClass(cx, cy, true);

			switch (mode) {
				case 1:
					paintBlob2(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				case 2:
					paintBlobRegion(m_htMapEditCopy, cx, cy, radius, texClass, boundaryTexClass);
					break;  
				case 3:
					paintScatter(m_htMapEditCopy, cx, cy, radius, texClass,
								TerrainMaterial::getPaintDensity());
					// NOTE: no break here matches your original fall-through to case 4
				case 4:
					paintSnake(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				case 5:
					paintOctopus(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				case 6:
					paintCircle(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				case 7:
					paintRing(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				case 8:
					paintSquareBorder(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
				default:
					paintBlobRegion(m_htMapEditCopy, cx, cy, radius, texClass);
					break;
			}
		}

		m_htMapEditCopy->optimizeTiles();

		// Expand update region to cover all centers
		IRegion2D rgn = { INT_MAX, INT_MAX, 0, 0 };
		for (Int d = 0; d < centerCount; d++) {
			Int lo_x = centers[d].x - radius;
			Int lo_y = centers[d].y - radius;
			Int hi_x = centers[d].x + radius + 1;
			Int hi_y = centers[d].y + radius + 1;
			if (lo_x < rgn.lo.x) rgn.lo.x = lo_x;
			if (lo_y < rgn.lo.y) rgn.lo.y = lo_y;
			if (hi_x > rgn.hi.x) rgn.hi.x = hi_x;
			if (hi_y > rgn.hi.y) rgn.hi.y = hi_y;
		}
		// Clamp to map extents
		if (rgn.lo.x < 0) rgn.lo.x = 0;
		if (rgn.lo.y < 0) rgn.lo.y = 0;
		if (rgn.hi.x > m_htMapEditCopy->getXExtent()) rgn.hi.x = m_htMapEditCopy->getXExtent();
		if (rgn.hi.y > m_htMapEditCopy->getYExtent()) rgn.hi.y = m_htMapEditCopy->getYExtent();

		pDoc->updateHeightMap(m_htMapEditCopy, false, rgn);
		pView->UpdateWindow();
		return;
	}

    // Check if we are in copy select mode (we'll copy the texture at the selected tile)
    if (TerrainMaterial::isCopySelectMode()) {
		Int size = getWidth();
		TerrainCopy::copy(pDoc->GetHeightMap(), TerrainCopy::getOrigin(ndx.x, size), TerrainCopy::getOrigin(ndx.y, size), size);
	}
	else if (TerrainMaterial::isCopyApplyMode()) {
		pasteCopiedArea(cpt, pView, pDoc);
	}
		else {

		Bool shiftKey = (0x8000 & ::GetAsyncKeyState(VK_SHIFT)) != 0;
        if (shiftKey){
			m_textureClassToDraw = TerrainMaterial::getBgTexClass();
		}
        else {
		    m_textureClassToDraw = TerrainMaterial::getFgTexClass();
		}
    }

//	WorldHeightMapEdit *pMap = pDoc->GetHeightMap();
	// just in case, release it.
	// REF_PTR_RELEASE(m_htMapEditCopy);
	// m_htMapEditCopy = pDoc->GetHeightMap()->duplicate();

    m_prevXIndex = -1;
    m_prevYIndex = -1;
    m_prevViewPt = viewPt;

    if (!TerrainMaterial::isCopySelectMode() && !TerrainMaterial::isCopyApplyMode() && !TerrainMaterial::isTogglePaintMode()) {
		REF_PTR_RELEASE(m_htMapEditCopy);
		m_htMapEditCopy = pDoc->GetHeightMap()->duplicate();
        mouseMoved(m, viewPt, pView, pDoc); // Only paint in normal mode
    }
}

/// Common mouse up code for left and right clicks.
void TileTool::mouseUp(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc) 
{
	if (m != TRACK_L && m != TRACK_R) return;
	if (m_htMapEditCopy) {
	#define DONT_DO_FULL_UPDATE
	#ifdef DO_FULL_UPDATE
		m_htMapEditCopy->optimizeTiles(); // force to optimize tileset
		IRegion2D partialRange = {0,0,0,0};
		pDoc->updateHeightMap(m_htMapEditCopy, false, partialRange);
	#endif
		WBDocUndoable *pUndo = new WBDocUndoable(pDoc, m_htMapEditCopy);
		pDoc->AddAndDoUndoable(pUndo);
		REF_PTR_RELEASE(pUndo); // belongs to pDoc now.
		REF_PTR_RELEASE(m_htMapEditCopy);

		if (s_numLostBlends > 0) {
			CString msg;
			msg.Format(_T("The map has no room for more blends (limit: %d).\n%d blends were not pasted, those tiles have a hard edge."), NUM_BLEND_TILES, s_numLostBlends);
			s_numLostBlends = 0;
			AfxMessageBox(msg, MB_OK | MB_ICONWARNING);
		}
	}
}

/// Common mouse moved code for left and right clicks.
void TileTool::mouseMoved(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc)
{
	Bool didAnything = false;
	Bool fullUpdate = false;
	Coord3D cpt;

	pView->viewToDocCoords(viewPt, &cpt);
	DrawObject::setFeedbackPos(cpt);

	if(TerrainMaterial::isTogglePaintMode()) {
		// In toggle paint mode, we only want to show feedback but not actually paint until mouse up
		// DrawObject::m_togglePaintFeedback = true;
		pView->Invalidate();
		return;
	} else {
		// DrawObject::m_togglePaintFeedback = false;
	}

	if (updateCopyPreview(cpt, pDoc) || TerrainMaterial::isCopyApplyMode()) {
		pView->Invalidate();
		return;
	}

	pView->Invalidate();
	pDoc->updateAllViews();
	if (m != TRACK_L && m != TRACK_R) return;

	if (TerrainMaterial::isCopySelectMode() || TerrainMaterial::isCopyApplyMode()) return;

	Int dx = m_prevViewPt.x - viewPt.x;
	Int dy = m_prevViewPt.y - viewPt.y;
	Int count = sqrt(dx*dx + dy*dy);
	Int k;

	Int totalMinX = m_htMapEditCopy->getXExtent();
	Int totalMinY = m_htMapEditCopy->getYExtent();
	Int totalMaxX = 0;
	Int totalMaxY = 0;

	// Cache map extents for mirror calculations
	const Int mapW = m_htMapEditCopy->getXExtent();
	const Int mapH = m_htMapEditCopy->getYExtent();

	count /= 2;
	if (count<1) count = 1;
	for (k=0; k<=count; k++) {
		CPoint curViewPt;
		curViewPt.x = viewPt.x + ((count-k)*dx)/count;
		curViewPt.y = viewPt.y + ((count-k)*dy)/count;

		if (k==0) {
			DEBUG_ASSERTCRASH(curViewPt.x == m_prevViewPt.x, ("Bad x"));
			DEBUG_ASSERTCRASH(curViewPt.y == m_prevViewPt.y, ("Bad y"));
		}
		if (k==count) {
			DEBUG_ASSERTCRASH(curViewPt.x == viewPt.x, ("Bad x"));
			DEBUG_ASSERTCRASH(curViewPt.y == viewPt.y, ("Bad y"));
		}

		CPoint ndx;
		Int width = getWidth();
		pView->viewToDocCoords(curViewPt, &cpt);
		getCenterIndex(&cpt, width, &ndx, pDoc);
		if (m_prevXIndex == ndx.x && m_prevYIndex == ndx.y) continue;

		m_prevXIndex = ndx.x;
		m_prevYIndex = ndx.y;

		// Build list of center indices to paint (primary + mirrors)
		CPoint centers[4];
		Int centerCount = 0;

		centers[centerCount++] = ndx; // always paint primary

		if (BigTileTool::getEnableMirror()) {
			// DEBUG_LOG(("Mirror enabled: calculating mirrored centers...\n"));
			// Mirrored center indices
			Int mx = (mapW - 1) - ndx.x; // X mirror
			Int my = (mapH - 1) - ndx.y; // Y mirror

			if (BigTileTool::getMirrorX()) {
				CPoint p; p.x = mx; p.y = ndx.y;
				centers[centerCount++] = p;
			}
			if (BigTileTool::getMirrorY()) {
				CPoint p; p.x = ndx.x; p.y = my;
				centers[centerCount++] = p;
			}
			// Diagonal (XY corner) — only when both X and Y mirrors are also active,
			// or when mirrorDiag is standalone
			if (BigTileTool::getMirrorDiag() || (BigTileTool::getMirrorX() && BigTileTool::getMirrorY())) {
				CPoint p; p.x = mx; p.y = my;
				centers[centerCount++] = p;
			}
		}

		// Paint all centers
		for (Int c = 0; c < centerCount; c++) {
			Int cx = centers[c].x;
			Int cy = centers[c].y;

			Int i, j;
			Int minX = cx - (width)/2;
			Int minY = cy - (width)/2;
			for (i=minX; i<minX+width; i++) {
				if (i<0 || i>=mapW) continue;
				for (j=minY; j<minY+width; j++) {
					if (j<0 || j>=mapH) continue;
					if (TerrainMaterial::isPaintingPathingInfo()) {
						m_htMapEditCopy->setCliff(i, j, !TerrainMaterial::isPaintingPassable());
					} else {
						if (m_htMapEditCopy->setTileNdx(i, j, m_textureClassToDraw, width==1)) {
							fullUpdate = true;
						}
					}
					didAnything = true;
					if (totalMinX>i) totalMinX = i;
					if (totalMinY>j) totalMinY = j;
					if (totalMaxX<i) totalMaxX = i;
					if (totalMaxY<j) totalMaxY = j;
				}
			}
		}
	}

	if (didAnything) {
		IRegion2D partialRange;
		partialRange.lo.x = totalMinX;
		partialRange.hi.x = totalMaxX+1;
		partialRange.lo.y = totalMinY;
		partialRange.hi.y = totalMaxY+1;
		if (fullUpdate) {
			m_htMapEditCopy->optimizeTiles();
		}
		pDoc->updateHeightMap(m_htMapEditCopy, !fullUpdate, partialRange);
	}

	pView->UpdateWindow();
	m_prevViewPt = viewPt;
}

/*************************************************************************
**                             BigTileTool
***************************************************************************/
Int BigTileTool::m_currentWidth = 0;
Int BigTileTool::m_currentHeight = 0;
Int BigTileTool::m_copyModeWidth = 0;

Bool BigTileTool::m_enableMirror;
Bool BigTileTool::m_mirrorX;
Bool BigTileTool::m_mirrorY;
Bool BigTileTool::m_mirrorDiag;

Bool BigTileTool::m_enableNoMixing = false;

/// Constructor
BigTileTool::BigTileTool(void)
{
	m_toolID = ID_BIG_TILE_TOOL;
}

/// Shows the terrain materials options panel.
void BigTileTool::setWidth(Int width) 
{
	m_currentWidth = width;
	DrawObject::setBrushFeedbackParms(true, m_currentWidth, 0, m_currentHeight);
}

void BigTileTool::setHeight(Int height) 
{
	m_currentHeight = height;
	DrawObject::setBrushFeedbackParms(true, m_currentWidth, 0, m_currentHeight);
}

/// Shows the terrain materials options panel.
void BigTileTool::activate() 
{
	CMainFrame::GetMainFrame()->showOptionsDialog(IDD_TERRAIN_MATERIAL);
	TerrainMaterial::setToolOptions(false);
	TerrainMaterial::setWidth(m_currentWidth);
	TerrainMaterial::setHeight(m_currentHeight);
	DrawObject::setDoBrushFeedback(true);

	if(TerrainMaterial::isTogglePaintMode()) {
		// we go into radius mode
		DrawObject::setBrushFeedbackParms(false, m_currentWidth, 0, m_currentHeight);
	} else {
		// square
		DrawObject::setBrushFeedbackParms(true, m_currentWidth, 0, m_currentHeight);
	}
}
