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

// DifficultyView.cpp

#include "StdAfx.h"
#include "DifficultyView.h"
#include "MainFrm.h"
#include "Common/MapObject.h"
#include "Common/WellKnownKeys.h"

namespace DifficultyView
{

static Bool s_loaded = false;
static Bool s_showRings = false;
static Int s_preview = PREVIEW_ALL;

// The settings are kept for the next start of WorldBuilder, like the other view options.
static void load()
{
	if (s_loaded)
		return;
	s_loaded = true;
	s_showRings = ::AfxGetApp()->GetProfileInt(MAIN_FRAME_SECTION, "ShowDifficultyRings", 0) != 0;
	s_preview = ::AfxGetApp()->GetProfileInt(MAIN_FRAME_SECTION, "PreviewDifficulty", PREVIEW_ALL);
	if (s_preview < PREVIEW_ALL || s_preview > PREVIEW_NORMAL)
		s_preview = PREVIEW_ALL;
}

Bool showRings()
{
	load();
	return s_showRings;
}

void setShowRings(Bool show)
{
	load();
	s_showRings = show;
	::AfxGetApp()->WriteProfileInt(MAIN_FRAME_SECTION, "ShowDifficultyRings", show ? 1 : 0);
}

Int getPreview()
{
	load();
	return s_preview;
}

void setPreview(Int preview)
{
	load();
	s_preview = preview;
	::AfxGetApp()->WriteProfileInt(MAIN_FRAME_SECTION, "PreviewDifficulty", preview);
}

Level getLevel(MapObject *obj)
{
	if (obj == NULL || obj->isWaypoint())
		return LEVEL_ALL;
	Bool exists = false;
	const AsciiString team = obj->getProperties()->getAsciiString(TheKey_originalOwner, &exists);
	if (!exists)
		return LEVEL_ALL;
	if (team.endsWith("_Hard"))
		return LEVEL_HARD;
	if (team.endsWith("_Normal"))
		return LEVEL_NORMAL;
	return LEVEL_ALL;
}

Bool isHidden(MapObject *obj)
{
	if (obj->getFlags() & FLAG_DONT_RENDER)
		return true;
	const Int preview = getPreview();
	if (preview == PREVIEW_ALL)
		return false;
	const Level level = getLevel(obj);
	if (preview == PREVIEW_EASY)
		return level != LEVEL_ALL;
	return level == LEVEL_HARD;
}

}
