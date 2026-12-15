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

// TerrainCopy.h
// The copied area of the copy modes of the tile tool. Holds textures, blends and heights.

#pragma once

#ifndef TERRAIN_COPY_H
#define TERRAIN_COPY_H

#include "Lib/BaseType.h"
#include "WHeightMapEdit.h"

/*
	The area is always a square of size x size cells, with (size+1) x (size+1) height points,
	even if a part of it was outside of the map. Cells and points outside are skipped on paste.

	Nothing in here is an index into the tables of the map it was copied from: those indexes
	are only good for one map and one location, and they change when the tiles are optimized.
*/
class TerrainCopy
{
public:
	enum {
		MAX_SIZE = 300,				///< Largest size the copy mode offers.
		MAX_PREVIEW_QUADS = 100	///< The preview has one quad per cell up to this size, and gets coarser above.
	};

	static Bool isEmpty(void);
	static void clear(void);
	static Int getSize(void);

	/// Lower left cell of an area of this size, for the center index of the tool.
	static Int getOrigin(Int centerIndex, Int size) { return centerIndex - size/2; }

	static void copy(WorldHeightMapEdit *pMap, Int originX, Int originY, Int size);

	/** Makes room for the textures that are not on the map yet. Returns false if they don't fit.
		Sets *pNeedFullUpdate if the tiles of the whole map have changed. */
	static Bool prepareTextures(WorldHeightMapEdit *pMap, Bool *pNeedFullUpdate);
	/** Pastes textures and blends. pMap is the copy being edited, pBefore the map as it was.
		Returns the number of blends that did not fit into the blend table. */
	static Int pasteTextures(WorldHeightMapEdit *pMap, WorldHeightMapEdit *pBefore, Int originX, Int originY, Int rotation, Bool flip);
	static void pasteHeights(WorldHeightMapEdit *pMap, Int originX, Int originY, Int rotation, Bool flip, Int addHeight, Bool raiseOnly);

	/// Height of a copied point, and where it lands inside of the rotated area. flip mirrors left and right before the rotation.
	static Int getPreviewPoint(Int x, Int y, Int rotation, Bool flip, Int addHeight, Int *pOutX, Int *pOutY);
};

#endif // TERRAIN_COPY_H
