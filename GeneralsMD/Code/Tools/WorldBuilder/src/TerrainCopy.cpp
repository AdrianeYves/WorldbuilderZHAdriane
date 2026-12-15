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

// TerrainCopy.cpp

#include "StdAfx.h"
#include "TerrainCopy.h"
#include <vector>

// Corners of a cell, counterclockwise:
//	3-----2
//	|     |
//	0-----1
// A blend covers 1 to 3 of them, so turning a blend is the same as turning its corners.
// See WorldHeightMap::getAlphaUVData.
#define CORNER(x) (1<<(x))

/// Blend of a copied cell.
struct CopiedBlend
{
	Short texClass;				///< Global texture class. -1 means no blend.
	Short edgeClass;			///< Global texture class of the custom edge. -1 means alpha blend.
	TBlendTileInfo info;	///< Only the shape is used, not the indexes.
};

struct CopiedCell
{
	Short texClass;				///< Global texture class. -1 means there is nothing to paste.
	CopiedBlend blend;
	CopiedBlend extraBlend;
};

struct CopiedPoint
{
	UnsignedByte height;
	Bool inMap;
};

static std::vector<CopiedCell> s_cells;
static std::vector<CopiedPoint> s_points;
static Int s_size = 0;

/// Turns an index of a square. last is the last valid index, rotation is counterclockwise.
/// flip mirrors left and right first.
static void rotateIndex(Int rotation, Bool flip, Int last, Int x, Int y, Int *pOutX, Int *pOutY)
{
	if (flip) x = last-x;
	switch (rotation) {
		case 90:	*pOutX = last-y;	*pOutY = x;				break;
		case 180:	*pOutX = last-x;	*pOutY = last-y;	break;
		case 270:	*pOutX = y;				*pOutY = last-x;	break;
		default:	*pOutX = x;				*pOutY = y;				break;
	}
}

static Int getBlendCorners(const TBlendTileInfo &info)
{
	Bool inverted = (info.inverted & INVERTED_MASK) != 0;
	if (info.horiz) return inverted ? (CORNER(0)|CORNER(3)) : (CORNER(1)|CORNER(2));
	if (info.vert) return inverted ? (CORNER(0)|CORNER(1)) : (CORNER(2)|CORNER(3));
	if (info.rightDiagonal) {
		if (inverted) return info.longDiagonal ? (CORNER(0)|CORNER(1)|CORNER(2)) : CORNER(1);
		return info.longDiagonal ? (CORNER(1)|CORNER(2)|CORNER(3)) : CORNER(2);
	}
	if (info.leftDiagonal) {
		if (inverted) return info.longDiagonal ? (CORNER(0)|CORNER(1)|CORNER(3)) : CORNER(0);
		return info.longDiagonal ? (CORNER(0)|CORNER(2)|CORNER(3)) : CORNER(3);
	}
	return 0;
}

/// Opposite of getBlendCorners. Clears the forced flip. Returns false if there is no such blend.
static Bool setBlendCorners(TBlendTileInfo *pInfo, Int corners)
{
	Bool horiz=false, vert=false, right=false, left=false, inverted=false, isLong=false;
	switch (corners) {
		case CORNER(0)|CORNER(3):						horiz = true; inverted = true; break;
		case CORNER(1)|CORNER(2):						horiz = true; break;
		case CORNER(0)|CORNER(1):						vert = true; inverted = true; break;
		case CORNER(2)|CORNER(3):						vert = true; break;
		case CORNER(1):											right = true; inverted = true; break;
		case CORNER(2):											right = true; break;
		case CORNER(0):											left = true; inverted = true; break;
		case CORNER(3):											left = true; break;
		case CORNER(0)|CORNER(1)|CORNER(2):	right = true; isLong = true; inverted = true; break;
		case CORNER(1)|CORNER(2)|CORNER(3):	right = true; isLong = true; break;
		case CORNER(0)|CORNER(1)|CORNER(3):	left = true; isLong = true; inverted = true; break;
		case CORNER(0)|CORNER(2)|CORNER(3):	left = true; isLong = true; break;
		default: return false;
	}
	pInfo->horiz = horiz;
	pInfo->vert = vert;
	pInfo->rightDiagonal = right;
	pInfo->leftDiagonal = left;
	pInfo->inverted = inverted ? INVERTED_MASK : 0;
	pInfo->longDiagonal = isLong;
	return true;
}

static void rotateBlend(TBlendTileInfo *pInfo, Int rotation, Bool flip)
{
	Int steps = (rotation/90) & 3;
	if (steps == 0 && !flip) return;
	Int corners = getBlendCorners(*pInfo);
	if (flip) {
		// left and right swap: 0 <-> 1, 3 <-> 2
		Int mirrored = 0;
		if (corners & CORNER(0)) mirrored |= CORNER(1);
		if (corners & CORNER(1)) mirrored |= CORNER(0);
		if (corners & CORNER(2)) mirrored |= CORNER(3);
		if (corners & CORNER(3)) mirrored |= CORNER(2);
		corners = mirrored;
	}
	corners = corners << steps;
	corners = (corners | (corners >> 4)) & 0x0f;
	setBlendCorners(pInfo, corners);
}

static Bool isDiagonal(const TBlendTileInfo &info)
{
	return info.rightDiagonal || info.leftDiagonal;
}

/// A cell with two blends is drawn twice, and both have to split the cell the same way.
static void matchFlips(TBlendTileInfo *pBlend, TBlendTileInfo *pExtra)
{
	const TBlendTileInfo *pDiagonal = NULL;
	if (isDiagonal(*pBlend)) pDiagonal = pBlend;
	else if (isDiagonal(*pExtra)) pDiagonal = pExtra;
	if (pDiagonal == NULL) return;

	Bool inverted = (pDiagonal->inverted & INVERTED_MASK) != 0;
	Bool flip = pDiagonal->rightDiagonal ? !inverted : inverted;
	if (!flip) return;
	if (!isDiagonal(*pBlend)) pBlend->inverted |= FLIPPED_MASK;
	if (!isDiagonal(*pExtra)) pExtra->inverted |= FLIPPED_MASK;
}

/// True if a cell next to this one has the texture.
static Bool hasNeighbor(WorldHeightMapEdit *pMap, Int x, Int y, Int texClass)
{
	for (Int j=y-1; j<=y+1; j++) {
		for (Int i=x-1; i<=x+1; i++) {
			if (i == x && j == y) continue;
			if (i<0 || j<0 || i>=pMap->getXExtent() || j>=pMap->getYExtent()) continue;
			if (pMap->getTextureClass(i, j, true) == texClass) return true;
		}
	}
	return false;
}

/// The part that needs the tables of the map.
class TerrainCopyAccess
{
public:
	static void getBlend(WorldHeightMapEdit *pMap, Int blendNdx, CopiedBlend *pBlend);
	static Bool allocateTexture(WorldHeightMapEdit *pMap, Int texClass, Bool *pAdded);
	static Int findBlend(WorldHeightMapEdit *pMap, Int x, Int y, const CopiedBlend &blend, const TBlendTileInfo &shape);
	static Int allocateEdge(WorldHeightMapEdit *pMap, Int edgeClass) { return pMap->allocateEdgeTiles(edgeClass); }
	static Int getBlendClass(WorldHeightMapEdit *pMap, Int blendNdx);
	static Int getNumEdges(WorldHeightMapEdit *pMap) { return pMap->m_numEdgeTextureClasses; }
};

Int TerrainCopyAccess::getBlendClass(WorldHeightMapEdit *pMap, Int blendNdx)
{
	if (blendNdx <= 0 || blendNdx >= pMap->m_numBlendedTiles) return -1;
	return pMap->getTextureClassFromNdx(pMap->m_blendedTiles[blendNdx].blendNdx);
}

void TerrainCopyAccess::getBlend(WorldHeightMapEdit *pMap, Int blendNdx, CopiedBlend *pBlend)
{
	memset(&pBlend->info, 0, sizeof(pBlend->info));
	pBlend->edgeClass = -1;
	pBlend->texClass = getBlendClass(pMap, blendNdx);
	if (pBlend->texClass < 0) return;

	pBlend->info = pMap->m_blendedTiles[blendNdx];
	Int edge = pBlend->info.customBlendEdgeClass;
	if (edge >= 0 && edge < pMap->m_numEdgeTextureClasses) {
		pBlend->edgeClass = pMap->m_edgeTextureClasses[edge].globalTextureClass;
	}
}

Bool TerrainCopyAccess::allocateTexture(WorldHeightMapEdit *pMap, Int texClass, Bool *pAdded)
{
	if (pMap->getFirstTile(texClass) >= 0) return true;
	if (pMap->m_numTextureClasses >= NUM_TEXTURE_CLASSES-1 || !pMap->canFitTexture(texClass)) return false;
	*pAdded = true;
	return pMap->allocateTiles(texClass) >= 0;
}

/// Returns the index of the blend for this cell, -1 if the blend table is full.
Int TerrainCopyAccess::findBlend(WorldHeightMapEdit *pMap, Int x, Int y, const CopiedBlend &blend, const TBlendTileInfo &shape)
{
	TBlendTileInfo info = shape;
	info.blendNdx = pMap->getBlendTileNdxForClass(x, y, blend.texClass);	// the part of the texture depends on the location.
	info.customBlendEdgeClass = blend.edgeClass < 0 ? -1 : pMap->allocateEdgeTiles(blend.edgeClass);
	return pMap->findOrCreateBlendTile(&info);
}

Bool TerrainCopy::isEmpty(void)
{
	return s_size <= 0;
}

void TerrainCopy::clear(void)
{
	s_cells.clear();
	s_points.clear();
	s_size = 0;
}

Int TerrainCopy::getSize(void)
{
	return s_size;
}

void TerrainCopy::copy(WorldHeightMapEdit *pMap, Int originX, Int originY, Int size)
{
	clear();
	if (pMap == NULL || size < 1) return;

	CopiedCell emptyCell;
	memset(&emptyCell, 0, sizeof(emptyCell));
	emptyCell.texClass = emptyCell.blend.texClass = emptyCell.extraBlend.texClass = -1;
	s_cells.resize(size*size, emptyCell);

	CopiedPoint emptyPoint;
	emptyPoint.height = 0;
	emptyPoint.inMap = false;
	s_points.resize((size+1)*(size+1), emptyPoint);
	s_size = size;

	const Int mapW = pMap->getXExtent();
	const Int mapH = pMap->getYExtent();
	for (Int y=0; y<=size; y++) {
		for (Int x=0; x<=size; x++) {
			Int mapX = originX+x;
			Int mapY = originY+y;
			Bool inMap = mapX>=0 && mapY>=0 && mapX<mapW && mapY<mapH;

			CopiedPoint &point = s_points[y*(size+1)+x];
			point.inMap = inMap;
			if (mapX < 0) mapX = 0;
			if (mapY < 0) mapY = 0;
			if (mapX >= mapW) mapX = mapW-1;
			if (mapY >= mapH) mapY = mapH-1;
			point.height = pMap->getHeight(mapX, mapY);

			if (!inMap || x == size || y == size) continue;
			CopiedCell &cell = s_cells[y*size+x];
			Int ndx = mapY*mapW+mapX;
			cell.texClass = pMap->getTextureClass(mapX, mapY, true);
			TerrainCopyAccess::getBlend(pMap, pMap->m_blendTileNdxes[ndx], &cell.blend);
			TerrainCopyAccess::getBlend(pMap, pMap->m_extraBlendTileNdxes[ndx], &cell.extraBlend);
		}
	}
}

Bool TerrainCopy::prepareTextures(WorldHeightMapEdit *pMap, Bool *pNeedFullUpdate)
{
	Bool used[NUM_TEXTURE_CLASSES];
	Bool usedEdge[NUM_TEXTURE_CLASSES];
	Int i;
	for (i=0; i<NUM_TEXTURE_CLASSES; i++) {
		used[i] = usedEdge[i] = false;
	}

	Int numBlends = 0;
	for (i=0; i<(Int)s_cells.size(); i++) {
		const CopiedCell &cell = s_cells[i];
		if (cell.texClass < 0) continue;
		used[cell.texClass] = true;
		if (cell.blend.texClass >= 0) {
			used[cell.blend.texClass] = true;
			if (cell.blend.edgeClass >= 0) usedEdge[cell.blend.edgeClass] = true;
			numBlends++;
		}
		if (cell.extraBlend.texClass >= 0) {
			used[cell.extraBlend.texClass] = true;
			if (cell.extraBlend.edgeClass >= 0) usedEdge[cell.extraBlend.edgeClass] = true;
			numBlends++;
		}
	}

	// Blends that are not used anymore stay in the table until the tiles are optimized.
	if (pMap->m_numBlendedTiles + numBlends > NUM_BLEND_TILES) {
		pMap->optimizeTiles();
		*pNeedFullUpdate = true;
	}

	Bool fits = false;
	for (Int attempt=0; attempt<2 && !fits; attempt++) {
		if (attempt > 0) {
			pMap->optimizeTiles();	// drops the textures that are not used anymore.
			*pNeedFullUpdate = true;
		}
		fits = true;
		for (i=0; i<NUM_TEXTURE_CLASSES && fits; i++) {
			if (used[i] && !TerrainCopyAccess::allocateTexture(pMap, i, pNeedFullUpdate)) fits = false;
		}
	}
	if (!fits) return false;

	Int numEdges = TerrainCopyAccess::getNumEdges(pMap);
	for (i=0; i<NUM_TEXTURE_CLASSES; i++) {
		if (usedEdge[i]) TerrainCopyAccess::allocateEdge(pMap, i);
	}
	if (numEdges != TerrainCopyAccess::getNumEdges(pMap)) *pNeedFullUpdate = true;
	return true;
}

Int TerrainCopy::pasteTextures(WorldHeightMapEdit *pMap, WorldHeightMapEdit *pBefore, Int originX, Int originY, Int rotation, Bool flip)
{
	const Int mapW = pMap->getXExtent();
	const Int mapH = pMap->getYExtent();
	Int numFailed = 0;
	Int x, y;

	for (y=0; y<s_size; y++) {
		for (x=0; x<s_size; x++) {
			const CopiedCell &cell = s_cells[y*s_size+x];
			if (cell.texClass < 0) continue;

			Int mapX, mapY;
			rotateIndex(rotation, flip, s_size-1, x, y, &mapX, &mapY);
			mapX += originX;
			mapY += originY;
			if (mapX<0 || mapY<0 || mapX>=mapW || mapY>=mapH) continue;

			pMap->setTileNdx(mapX, mapY, cell.texClass, false);	// also removes the blends.
			if (cell.blend.texClass < 0) continue;

			TBlendTileInfo shape = cell.blend.info;
			TBlendTileInfo extraShape = cell.extraBlend.info;
			Bool hasExtra = cell.extraBlend.texClass >= 0;
			if (rotation != 0 || flip) {
				rotateBlend(&shape, rotation, flip);
				if (hasExtra) {
					rotateBlend(&extraShape, rotation, flip);
					matchFlips(&shape, &extraShape);
				}
			}

			Int ndx = mapY*mapW+mapX;
			Int blendNdx = TerrainCopyAccess::findBlend(pMap, mapX, mapY, cell.blend, shape);
			if (blendNdx < 0) {
				numFailed++;
				continue;
			}
			pMap->m_blendTileNdxes[ndx] = blendNdx;

			if (hasExtra) {
				blendNdx = TerrainCopyAccess::findBlend(pMap, mapX, mapY, cell.extraBlend, extraShape);
				if (blendNdx < 0) {
					numFailed++;
					continue;
				}
				pMap->m_extraBlendTileNdxes[ndx] = blendNdx;
			}
		}
	}

	// The cells around the area may still blend into a texture that was replaced.
	for (y=originY-1; y<=originY+s_size; y++) {
		if (y<0 || y>=mapH) continue;
		for (x=originX-1; x<=originX+s_size; x++) {
			if (x<0 || x>=mapW) continue;
			if (x>=originX && x<originX+s_size && y>=originY && y<originY+s_size) continue;

			Int ndx = y*mapW+x;
			Int texClass = TerrainCopyAccess::getBlendClass(pMap, pMap->m_extraBlendTileNdxes[ndx]);
			if (texClass >= 0 && hasNeighbor(pBefore, x, y, texClass) && !hasNeighbor(pMap, x, y, texClass)) {
				pMap->m_extraBlendTileNdxes[ndx] = 0;
			}
			texClass = TerrainCopyAccess::getBlendClass(pMap, pMap->m_blendTileNdxes[ndx]);
			if (texClass >= 0 && hasNeighbor(pBefore, x, y, texClass) && !hasNeighbor(pMap, x, y, texClass)) {
				// There can't be a second blend without a first one.
				pMap->m_blendTileNdxes[ndx] = pMap->m_extraBlendTileNdxes[ndx];
				pMap->m_extraBlendTileNdxes[ndx] = 0;
			}
		}
	}
	return numFailed;
}

void TerrainCopy::pasteHeights(WorldHeightMapEdit *pMap, Int originX, Int originY, Int rotation, Bool flip, Int addHeight, Bool raiseOnly)
{
	for (Int y=0; y<=s_size; y++) {
		for (Int x=0; x<=s_size; x++) {
			if (s_size < 1 || !s_points[y*(s_size+1)+x].inMap) continue;
			Int mapX, mapY;
			Int height = getPreviewPoint(x, y, rotation, flip, addHeight, &mapX, &mapY);
			mapX += originX;
			mapY += originY;
			if (mapX<0 || mapY<0 || mapX>=pMap->getXExtent() || mapY>=pMap->getYExtent()) continue;
			if (raiseOnly && height <= pMap->getHeight(mapX, mapY)) continue;
			pMap->setHeight(mapX, mapY, height);
		}
	}
}

Int TerrainCopy::getPreviewPoint(Int x, Int y, Int rotation, Bool flip, Int addHeight, Int *pOutX, Int *pOutY)
{
	rotateIndex(rotation, flip, s_size, x, y, pOutX, pOutY);
	Int height = s_points[y*(s_size+1)+x].height + addHeight;
	if (height < WorldHeightMap::getMinHeightValue()) height = WorldHeightMap::getMinHeightValue();
	if (height > WorldHeightMap::getMaxHeightValue()) height = WorldHeightMap::getMaxHeightValue();
	return height;
}
