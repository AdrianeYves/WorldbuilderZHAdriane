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

// CityOptions.h
// Options panel of the city tool, and the city sets read from CitySets.ini in the user data folder
// (next to Grovesets.ini).

#pragma once

#ifndef CityOptions_H
#define CityOptions_H

#include "OptionsPanel.h"
#include "CityTool.h"
#include "Common/AsciiString.h"
#include <vector>

class ThingTemplate;

/// One object of a city set.
struct CityItem
{
	AsciiString name;
	Int weight;									///< how often it is picked
	Real angle;									///< extra turn, in radians, added to the facing
	const ThingTemplate *thing;
};

/// One object of a landmark, placed from the landmark's middle.
struct CityPiece
{
	const ThingTemplate *thing;
	Real x, y;									///< spot, from the middle of the landmark
	Real angle;									///< radians
};

/// A group of objects always placed together, like a stadium: a [Landmark Name] section.
struct CityLandmark
{
	AsciiString name;
	Int weight;									///< how often it is picked, from the set's Landmark line
	std::vector<CityPiece> pieces;
	Int missing;								///< piece names that are not objects of the game
	AsciiString firstMissing;
};

/// A city set: the buildings and props of one kind of town.
struct CitySet
{
	AsciiString name;
	AsciiString road;						///< road picked when the set is chosen
	AsciiString mainRoad;
	AsciiString alleyRoad;
	AsciiString parkingRoad;
	AsciiString sidewalk;
	Real sidewalkOffset;				///< from the road's edge to the sidewalk's middle, -1: touching the road
	Bool endCaps;								///< end caps where a street stops at a main road of another type
	Real buildingAngle;					///< turn added to every building, radians
	Real lightAngle;						///< turn added to every street light, radians
	std::vector<CityItem> buildings;
	std::vector<CityItem> trash;
	std::vector<CityItem> bushes;
	std::vector<CityItem> lights;
	std::vector<CityItem> cars;
	std::vector<CityItem> streetProps;
	std::vector<CityLandmark> landmarks;
	std::vector<CityItem> walls;			///< wall pieces of the walled blocks
	std::vector<CityItem> corners;		///< their corner pieces
	std::vector<CityItem> gates;			///< their gates
	std::vector<CityItem> market;			///< stalls inside a wall: a walled block with these is a market
	Real wallLength;						///< length of one wall piece
	Real wallAngle;							///< turn added to the wall pieces, radians
	Real wallOffset;						///< wall and gate pieces moved out from the corners' line
	Int missing;								///< names that are not objects of the game
	AsciiString firstMissing;
};

class CityOptions : public COptionsPanel
{
public:
	CityOptions(CWnd* pParent = NULL);

	enum { IDD = IDD_CITY_OPTIONS };

	/// The panel's settings, for the tool.
	static void getSettings(CitySettings *settings);
	/// The chosen city set, or NULL.
	static const CitySet *getCurrentSet(void);
	/// Text under the Generate buttons.
	static void setStatus(const char *text);

protected:
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual void OnOK(){return;};
	virtual void OnCancel(){return;};
	virtual BOOL OnInitDialog();

	afx_msg void OnSetChanged();
	afx_msg void OnEditSets();
	afx_msg void OnReloadSets();
	afx_msg void OnResetSets();
	afx_msg void OnNewSeed();
	afx_msg void OnGenerate();
	afx_msg void OnRegenerate();
	afx_msg void OnClear();
	afx_msg void OnSettingChanged();
	afx_msg void OnLayoutChanged();
	DECLARE_MESSAGE_MAP()

	static CityOptions *m_staticThis;
	static std::vector<CitySet> m_sets;
	static Int m_currentSet;
	Bool m_updating;

	void loadSets(void);
	void fillRoadCombos(void);
	void showSetInfo(void);
	void updateLayoutControls(void);
	void saveSettings(void);
	void selectRoad(Int comboId, const AsciiString &name);
	static AsciiString getSetsFile(void);
	static Bool writeDefaultSets(const AsciiString &path);
};

#endif
