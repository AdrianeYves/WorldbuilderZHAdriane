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

// DifficultyView.h
// Shows which objects are only there on some difficulties. Objects in a team whose name ends with
// _Normal are there on Normal and Hard, in a team that ends with _Hard only on Hard, the scripts of
// Coop Scripts / Difficulty Teams remove them on the other difficulties. They can get a colored ring,
// and the view can hide them to look at the map the way it is on Easy or Normal. Nothing of this is
// saved in the map.

#pragma once

class MapObject;

namespace DifficultyView
{
	/// On which difficulties an object is there, from the name of its team.
	enum Level
	{
		LEVEL_ALL,		///< every difficulty
		LEVEL_NORMAL,	///< Normal and Hard
		LEVEL_HARD		///< Hard only
	};

	/// What the view shows.
	enum Preview
	{
		PREVIEW_ALL,		///< every object, like Hard
		PREVIEW_EASY,		///< without the _Normal and _Hard teams
		PREVIEW_NORMAL	///< without the _Hard teams
	};

	Bool showRings();
	void setShowRings(Bool show);

	Int getPreview();
	void setPreview(Int preview);

	Level getLevel(MapObject *obj);

	/// Hidden by its layer, or by the preview of a difficulty. Use it where the view skips FLAG_DONT_RENDER.
	Bool isHidden(MapObject *obj);
}
