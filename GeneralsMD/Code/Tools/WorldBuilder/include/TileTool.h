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

// TileTool.h
// Texture tiling tools for worldbuilder.
// Author: John Ahlquist, April 2001

#pragma once

#ifndef TILETOOL_H
#define TILETOOL_H

#define TILE_OPTION_PANEL "TileOptionPanel"

#include "Tool.h"
class WorldHeightMapEdit;
/*************************************************************************
**                             TileTool
***************************************************************************/
class TileTool : public Tool 
{
protected:

	WorldHeightMapEdit *m_htMapEditCopy; //< ref counted.
	Int									m_textureClassToDraw;
	CPoint							m_prevViewPt;

public:
	TileTool(void);
	~TileTool(void);

public:
	virtual void mouseDown(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);
	virtual void mouseUp(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);
	virtual void mouseMoved(TTrackingMode m, CPoint viewPt, WbView* pView, CWorldBuilderDoc *pDoc);
	virtual WorldHeightMapEdit *getHeightMap(void) {return m_htMapEditCopy;};
	virtual void activate(); ///< Become the current tool.
	virtual void deactivate();
	virtual Int getWidth(void) {return 1;};
	static void clearCopiedTiles(); ///< Forgets the copied area.

protected:
	Bool updateCopyPreview(Coord3D cpt, CWorldBuilderDoc *pDoc); ///< Returns true if there is something to show.
	void pasteCopiedArea(Coord3D cpt, WbView* pView, CWorldBuilderDoc *pDoc);
};

/*************************************************************************
**                             BigTileTool
***************************************************************************/
class BigTileTool : public TileTool 
{

protected:
	static Int m_currentWidth;
	static Int m_currentHeight;
	static Int m_copyModeWidth; 

	static Bool m_enableMirror;
	static Bool m_mirrorX;   // left/right
    static Bool m_mirrorY;   // top/bottom
    static Bool m_mirrorDiag; // diagonal only (XY corner)

	static Bool m_enableNoMixing; // if true, don't allow blending of different texture classes when auto-blending.

public:
 	virtual void activate(); ///< Become the current tool.

public:
	BigTileTool(void);

	static void setWidth(Int width) ;
	virtual Int getWidth(void) {return m_currentWidth;};
	static void setHeight(Int height) ;
	virtual Int getHeight(void) {return m_currentHeight;};

	static Bool getEnableMirror() { return m_enableMirror; }
	static Bool getMirrorX() { return m_mirrorX; }
	static Bool getMirrorY() { return m_mirrorY; }
	static Bool getMirrorDiag() { return m_mirrorDiag; }

	static Bool getEnableNoMixing() { return m_enableNoMixing; }

	static void toggleMirror() { m_enableMirror = !m_enableMirror; }
	static void toggleMirrorX() { m_mirrorX = !m_mirrorX; }
	static void toggleMirrorY() { m_mirrorY = !m_mirrorY; }
	static void toggleMirrorXY() { m_mirrorDiag = !m_mirrorDiag; }

	static void toggleNoMixing() { m_enableNoMixing = !m_enableNoMixing; }

	// Used by TerrainMaterial dialog to get/set current width.
	static Int getCurrentWidth(void) {return m_currentWidth;};
	static Int getCurrentHeight(void) {return m_currentHeight;};

	static Int getCopyModeWidth(void) {
		return ::AfxGetApp()->GetProfileInt(TILE_OPTION_PANEL, "CopyModeWidth", 20);
	}
	static Int getTileToolWidth(void) {
		return ::AfxGetApp()->GetProfileInt(TILE_OPTION_PANEL, "TileToolWidth", 3);
	}
	static void setCopyModeWidth(Int width) {
		::AfxGetApp()->WriteProfileInt(TILE_OPTION_PANEL, "CopyModeWidth", width);
	}
	static void setTileToolWidth(Int width) {
		::AfxGetApp()->WriteProfileInt(TILE_OPTION_PANEL, "TileToolWidth", width);
	}
};
#endif //TOOL_H
