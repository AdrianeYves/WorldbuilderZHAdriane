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

// CoopDebugPanel.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopDebugPanel.h"

#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "GameClient/CoopMapInfo.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/CoopDebug.h"
#include "GameLogic/CoopEnemyScaling.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

namespace CoopDebugPanel
{

enum View
{
	VIEW_NONE,
	VIEW_CHEATS,
	VIEW_TEAMS,
	VIEW_SETTINGS,	///< the coop options that the host sent
	VIEW_MAP_POINTS,	///< what waypoints and areas to draw on the map
};

// TheSuperHackers @feature AdrianeYves 24/12/2026 Waypoints and areas drawn on the map.
enum ShowMode
{
	SHOW_OFF,
	SHOW_COOP,	///< the ones of coop players and of the skirmish AI of coop computer players
	SHOW_ALL,

	SHOW_COUNT
};

enum Filter
{
	FILTER_ACTIVE,	///< being built or on the map
	FILTER_WAITING,	///< not spawned yet
	FILTER_GONE,		///< destroyed, cancelled or merged
	FILTER_ALL,

	FILTER_COUNT
};

enum Action
{
	ACTION_TOGGLE_VIEW,
	ACTION_CHEAT,
	ACTION_KILL_SELECTED,
	ACTION_NEXT_FILTER,
	ACTION_NEXT_SIDE,
	ACTION_NEXT_WAYPOINT_MODE,
	ACTION_NEXT_AREA_MODE,
	ACTION_TOGGLE_NAMES,
};

struct Button
{
	IRegion2D region;
	Action action;
	Int value;
};

static const Int MARGIN = 6;
static const Int MAX_TEAM_ROWS = 18;
static const UnsignedInt TEAM_REFRESH_MS = 500;

static const Color PANEL_COLOR_BACKGROUND = GameMakeColor(0, 0, 0, 170);
static const Color PANEL_COLOR_BUTTON = GameMakeColor(50, 60, 80, 220);
static const Color PANEL_COLOR_BUTTON_ON = GameMakeColor(30, 120, 50, 230);
static const Color PANEL_COLOR_BORDER = GameMakeColor(120, 140, 170, 255);
static const Color PANEL_COLOR_TEXT = GameMakeColor(255, 255, 255, 255);
static const Color PANEL_COLOR_DIM = GameMakeColor(170, 170, 170, 255);
static const Color PANEL_COLOR_SHADOW = GameMakeColor(0, 0, 0, 255);

static Bool s_isHidden = FALSE;
static View s_view = VIEW_NONE;
static Filter s_filter = FILTER_ACTIVE;
static AsciiString s_sideName;	///< only show teams of this side, all sides if empty
static Int s_scroll = 0;
static ShowMode s_waypointMode = SHOW_OFF;
static ShowMode s_areaMode = SHOW_OFF;
static Bool s_showNames = TRUE;

static std::vector<CoopDebug::TeamReport> s_reports;
static UnsignedInt s_reportsTime = 0;

// The layout of the last drawn frame, for the mouse.
static std::vector<Button> s_buttons;
static IRegion2D s_region;

// Display strings are expensive to build, so each one is reused for the text at the same position.
static std::vector<DisplayString*> s_strings;
static size_t s_numUsedStrings = 0;
static GameFont* s_font = nullptr;

//-------------------------------------------------------------------------------------------------
static void clear()
{
	for (size_t i = 0; i < s_strings.size(); ++i)
		TheDisplayStringManager->freeDisplayString(s_strings[i]);
	s_strings.clear();
	s_numUsedStrings = 0;
	s_font = nullptr;
	s_buttons.clear();
	s_reports.clear();
	s_reportsTime = 0;
	s_sideName.clear();
	s_scroll = 0;
	s_region.lo.x = s_region.lo.y = s_region.hi.x = s_region.hi.y = 0;
}

//-------------------------------------------------------------------------------------------------
static Bool isInside(const IRegion2D& region, const ICoord2D& pos)
{
	return pos.x >= region.lo.x && pos.x < region.hi.x && pos.y >= region.lo.y && pos.y < region.hi.y;
}

//-------------------------------------------------------------------------------------------------
static Bool isPlayback()
{
	return TheRecorder && TheRecorder->isPlaybackMode();
}

//-------------------------------------------------------------------------------------------------
static void drawText(const AsciiString& text, Int x, Int y, Int width, Color color)
{
	if (s_numUsedStrings == s_strings.size())
	{
		DisplayString* newString = TheDisplayStringManager->newDisplayString();
		newString->setFont(s_font);
		s_strings.push_back(newString);
	}
	DisplayString* string = s_strings[s_numUsedStrings++];

	UnicodeString unicodeText;
	unicodeText.translate(text);
	if (string->getText().compare(unicodeText) != 0)
		string->setText(unicodeText);

	IRegion2D clipRegion;
	clipRegion.lo.x = x;
	clipRegion.lo.y = y;
	clipRegion.hi.x = x + width;
	clipRegion.hi.y = y + s_font->height + 2;
	string->setClipRegion(&clipRegion);
	string->draw(x, y, color, PANEL_COLOR_SHADOW);
}

//-------------------------------------------------------------------------------------------------
static Int getRowHeight()
{
	return s_font->height + 6;
}

//-------------------------------------------------------------------------------------------------
static void drawButton(const AsciiString& text, Int x, Int y, Int width, Action action, Int value, Bool isOn)
{
	const Int height = getRowHeight() - 2;
	TheDisplay->drawFillRect(x, y, width, height, isOn ? PANEL_COLOR_BUTTON_ON : PANEL_COLOR_BUTTON);
	TheDisplay->drawOpenRect(x, y, width, height, 1.0f, PANEL_COLOR_BORDER);
	drawText(text, x + MARGIN, y + 2, width - 2 * MARGIN, PANEL_COLOR_TEXT);

	Button button;
	button.region.lo.x = x;
	button.region.lo.y = y;
	button.region.hi.x = x + width;
	button.region.hi.y = y + height;
	button.action = action;
	button.value = value;
	s_buttons.push_back(button);
}

//-------------------------------------------------------------------------------------------------
static void drawBackground(Int x, Int y, Int width, Int height)
{
	TheDisplay->drawFillRect(x, y, width, height, PANEL_COLOR_BACKGROUND);
	s_region.hi.x = std::max(s_region.hi.x, x + width);
	s_region.hi.y = std::max(s_region.hi.y, y + height);
}

//-------------------------------------------------------------------------------------------------
static void drawCheats(Int x, Int y, Int charWidth)
{
	struct CheatButton
	{
		const char* text;
		Action action;
		CoopDebug::Cheat cheat;
	};
	static const CheatButton cheatButtons[] =
	{
		{ "Reveal map", ACTION_CHEAT, CoopDebug::CHEAT_REVEAL_MAP },
		{ "Instant build", ACTION_CHEAT, CoopDebug::CHEAT_INSTANT_BUILD },
		{ "Invincible", ACTION_CHEAT, CoopDebug::CHEAT_INVINCIBLE },
		{ "+10000 money", ACTION_CHEAT, CoopDebug::CHEAT_ADD_MONEY },
		{ "+1 rank", ACTION_CHEAT, CoopDebug::CHEAT_ADD_RANK },
		{ "+5 general's points", ACTION_CHEAT, CoopDebug::CHEAT_ADD_GENERALS_POINTS },
		{ "Kill selected", ACTION_KILL_SELECTED, CoopDebug::CHEAT_KILL_OBJECT },
		{ "Kill all enemy units", ACTION_CHEAT, CoopDebug::CHEAT_KILL_ENEMY_UNITS },
		{ "Win mission", ACTION_CHEAT, CoopDebug::CHEAT_WIN },
		{ "Lose mission", ACTION_CHEAT, CoopDebug::CHEAT_LOSE },
	};

	const Int width = 28 * charWidth;
	const Int rowHeight = getRowHeight();
	if (isPlayback())
	{
		drawBackground(x, y, width, rowHeight + 2 * MARGIN);
		drawText("No cheats in replays", x + MARGIN, y + MARGIN, width - 2 * MARGIN, PANEL_COLOR_DIM);
		return;
	}

	drawBackground(x, y, width, (Int)ARRAY_SIZE(cheatButtons) * rowHeight + 2 * MARGIN);
	y += MARGIN;
	const Player* localPlayer = ThePlayerList->getLocalPlayer();
	for (size_t i = 0; i < ARRAY_SIZE(cheatButtons); ++i)
	{
		const CheatButton& button = cheatButtons[i];
		const Bool isOn = CoopDebug::isCheatOn(localPlayer, button.cheat);
		AsciiString text = button.text;
		if (isOn)
			text.concat(": ON");
		drawButton(text, x + MARGIN, y, width - 2 * MARGIN, button.action, button.cheat, isOn);
		y += rowHeight;
	}
}

//-------------------------------------------------------------------------------------------------
static Color getStateColor(CoopDebug::TeamState state)
{
	switch (state)
	{
		case CoopDebug::TEAM_STATE_BUILDING: return GameMakeColor(255, 220, 70, 255);
		case CoopDebug::TEAM_STATE_QUEUED: return GameMakeColor(255, 160, 60, 255);
		case CoopDebug::TEAM_STATE_GATHERING: return GameMakeColor(120, 220, 255, 255);
		case CoopDebug::TEAM_STATE_ALIVE: return GameMakeColor(110, 240, 110, 255);
		case CoopDebug::TEAM_STATE_DESTROYED: return GameMakeColor(255, 100, 100, 255);
		default: return PANEL_COLOR_DIM;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool passesFilter(const CoopDebug::TeamReport& report)
{
	if (s_sideName.isNotEmpty() && report.sideName != s_sideName)
		return FALSE;

	switch (s_filter)
	{
		case FILTER_ACTIVE: return report.state <= CoopDebug::TEAM_STATE_ALIVE;
		case FILTER_GONE: return report.state > CoopDebug::TEAM_STATE_ALIVE && report.state < CoopDebug::TEAM_STATE_WAITING;
		case FILTER_WAITING: return report.state >= CoopDebug::TEAM_STATE_WAITING;
		default: return TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
static void drawTeams(Int x, Int y, Int charWidth)
{
	const UnsignedInt now = timeGetTime();
	if (s_reportsTime == 0 || now - s_reportsTime >= TEAM_REFRESH_MS)
	{
		CoopDebug::getTeamReports(s_reports);
		s_reportsTime = now;
	}

	std::vector<const CoopDebug::TeamReport*> rows;
	for (size_t i = 0; i < s_reports.size(); ++i)
	{
		if (passesFilter(s_reports[i]))
			rows.push_back(&s_reports[i]);
	}

	// Leave space for the control bar.
	const Int rowHeight = getRowHeight();
	const Int availableHeight = (Int)TheDisplay->getHeight() * 7 / 10 - y - 2 * MARGIN;
	const Int maxRows = std::clamp(availableHeight / rowHeight - 3, 1, (Int)MAX_TEAM_ROWS);
	s_scroll = std::clamp(s_scroll, 0, std::max(0, (Int)rows.size() - maxRows));
	const Int numRows = std::min(maxRows, (Int)rows.size() - s_scroll);

	const Int sideWidth = 22 * charWidth;
	const Int teamWidth = 32 * charWidth;
	const Int stateWidth = 44 * charWidth;
	const Int numberWidth = 8 * charWidth;
	const Int width = std::min(sideWidth + teamWidth + stateWidth + 3 * numberWidth + 2 * MARGIN, (Int)TheDisplay->getWidth() - 2 * x);

	drawBackground(x, y, width, (std::max(numRows, 1) + 3) * rowHeight + 2 * MARGIN);
	x += MARGIN;
	y += MARGIN;

	static const char* const filterNames[] = { "Show: active", "Show: not spawned", "Show: gone", "Show: all" };
	static_assert(ARRAY_SIZE(filterNames) == FILTER_COUNT, "Incorrect array size");
	AsciiString text;
	drawButton(filterNames[s_filter], x, y, 22 * charWidth, ACTION_NEXT_FILTER, 0, FALSE);
	text.format("Side: %s", s_sideName.isEmpty() ? "all" : s_sideName.str());
	drawButton(text, x + 23 * charWidth, y, 26 * charWidth, ACTION_NEXT_SIDE, 0, FALSE);
	y += rowHeight;

	const Int teamX = x + sideWidth;
	const Int stateX = teamX + teamWidth;
	const Int unitsX = stateX + stateWidth;
	const Int spawnedX = unitsX + numberWidth;
	const Int lostX = spawnedX + numberWidth;
	drawText("Side", x, y, sideWidth, PANEL_COLOR_DIM);
	drawText("Team", teamX, y, teamWidth, PANEL_COLOR_DIM);
	drawText("Status", stateX, y, stateWidth, PANEL_COLOR_DIM);
	drawText("Units", unitsX, y, numberWidth, PANEL_COLOR_DIM);
	drawText("Built", spawnedX, y, numberWidth, PANEL_COLOR_DIM);
	drawText("Lost", lostX, y, numberWidth, PANEL_COLOR_DIM);
	y += rowHeight;

	if (rows.empty())
	{
		drawText("No teams", x, y, teamWidth, PANEL_COLOR_DIM);
		y += rowHeight;
	}
	const Int gap = charWidth;
	for (Int row = 0; row < numRows; ++row)
	{
		const CoopDebug::TeamReport& report = *rows[s_scroll + row];
		drawText(report.sideName, x, y, sideWidth - gap, report.sideColor | PANEL_COLOR_SHADOW);
		drawText(report.teamName, teamX, y, teamWidth - gap, PANEL_COLOR_TEXT);
		drawText(report.stateText, stateX, y, stateWidth - gap, getStateColor(report.state));
		text.format("%d", report.numUnits);
		drawText(text, unitsX, y, numberWidth, PANEL_COLOR_TEXT);
		text.format("%d", report.numSpawned);
		drawText(text, spawnedX, y, numberWidth, PANEL_COLOR_TEXT);
		text.format("%d", report.numLost);
		drawText(text, lostX, y, numberWidth, PANEL_COLOR_TEXT);
		y += rowHeight;
	}

	if ((Int)rows.size() > numRows)
		text.format("%d-%d of %d teams, scroll with the mouse wheel", s_scroll + 1, s_scroll + numRows, (Int)rows.size());
	else
		text.format("%d teams", (Int)rows.size());
	drawText(text, x, y, width - 2 * MARGIN, PANEL_COLOR_DIM);
}

//-------------------------------------------------------------------------------------------------
static void drawSetting(const char* name, const AsciiString& value, Int x, Int& y, Int charWidth)
{
	drawText(AsciiString(name), x, y, 26 * charWidth, PANEL_COLOR_DIM);
	drawText(value, x + 27 * charWidth, y, 32 * charWidth, PANEL_COLOR_TEXT);
	y += getRowHeight();
}

//-------------------------------------------------------------------------------------------------
static AsciiString formatEnemyPercent(Int percentPerPlayer, Int numExtraPlayers)
{
	AsciiString text;
	if (percentPerPlayer <= 0)
		text = "off";
	else
		text.format("+%d%%  (%d%% x %d extra players)", percentPerPlayer * numExtraPlayers, percentPerPlayer, numExtraPlayers);
	return text;
}

//-------------------------------------------------------------------------------------------------
static AsciiString formatPlayerMask(Int mask)
{
	AsciiString text;
	for (Int coopIndex = 1; coopIndex <= MAX_SLOTS; ++coopIndex)
	{
		if ((mask & (1 << (coopIndex - 1))) == 0)
			continue;
		AsciiString name;
		name.format(text.isEmpty() ? "%d" : ", %d", coopIndex);
		text.concat(name);
	}
	if (text.isEmpty())
		text = "none";
	return text;
}

//-------------------------------------------------------------------------------------------------
static void drawSettings(Int x, Int y, Int charWidth)
{
	const Int numLines = 15;
	drawBackground(x, y, 60 * charWidth + 2 * MARGIN, numLines * getRowHeight() + 2 * MARGIN);
	x += MARGIN;
	y += MARGIN;

	if (!TheGameInfo)
	{
		drawText(AsciiString("No game info"), x, y, 30 * charWidth, PANEL_COLOR_DIM);
		return;
	}

	// These are the options that the host sent, so they are the same for everybody.
	const CoopOptions& options = TheGameInfo->getCoopOptions();
	const Int numExtraPlayers = CoopEnemyScaling::getNumExtraPlayers();
	static const char* const difficultyNames[] = { "Easy", "Normal", "Hard" };
	static_assert(ARRAY_SIZE(difficultyNames) == DIFFICULTY_COUNT, "Incorrect array size");
	AsciiString text;

	text = (options.difficulty >= 0 && options.difficulty < DIFFICULTY_COUNT) ? difficultyNames[options.difficulty] : "?";
	drawSetting("Difficulty", text, x, y, charWidth);
	text.format("%d", numExtraPlayers);
	drawSetting("Extra players", text, x, y, charWidth);
	drawSetting("Enemy units", formatEnemyPercent(options.enemyUnitsPercent, numExtraPlayers), x, y, charWidth);
	drawSetting("Enemy money", formatEnemyPercent(options.enemyMoneyPercent, numExtraPlayers), x, y, charWidth);
	drawSetting("Enemy build speed", formatEnemyPercent(options.enemyBuildSpeedPercent, numExtraPlayers), x, y, charWidth);
	drawSetting("Enemy building health", formatEnemyPercent(options.enemyBuildingHealthPercent, numExtraPlayers), x, y, charWidth);
	drawSetting("Disable money selector", AsciiString(options.isCashLocked ? "Yes" : "No"), x, y, charWidth);
	drawSetting("On host leave", AsciiString(CoopOptions::OnHostLeaveNames[options.onHostLeave]), x, y, charWidth);
	drawSetting("Share money", AsciiString(options.isMoneyShared ? "Yes" : "No"), x, y, charWidth);
	drawSetting("Share tech bonuses", AsciiString(options.isTechShared ? "Yes" : "No"), x, y, charWidth);
	drawSetting("Skirmish AI (players)", formatPlayerMask(options.allowAIMask & ~options.mapAIMask), x, y, charWidth);
	drawSetting("Map AI (players)", formatPlayerMask(options.allowAIMask & options.mapAIMask), x, y, charWidth);
	drawSetting("Remove if empty (players)", formatPlayerMask(options.removeIfEmptyMask), x, y, charWidth);

	// Players with the waypoint Coop_Player_N get a starting base and can choose its faction.
	Int startWaypointMask = 0;
	for (Int sideIndex = 0; sideIndex < MAX_SLOTS; ++sideIndex)
	{
		const CoopMapInfo::SideInfo* side = CoopMapInfo::getSide(TheGameInfo->getMap(), sideIndex);
		if (side && side->hasStartWaypoint)
			startWaypointMask |= 1 << sideIndex;
	}
	drawSetting("Faction choice (players)", formatPlayerMask(startWaypointMask), x, y, charWidth);
	drawSetting("Options text", options.toString(), x, y, charWidth);
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @feature AdrianeYves 24/12/2026 Waypoints and areas drawn on the map.

static const Real SEGMENT_LENGTH = 40.0f;	///< lines are drawn in pieces that follow the ground
static const Int MAX_SEGMENTS = 200;
static const Int NAME_CHARS = 40;

static const char* const s_showModeNames[] = { "Off", "Coop", "All" };
static_assert(ARRAY_SIZE(s_showModeNames) == SHOW_COUNT, "Incorrect array size");

static const Color MAP_COLOR_START = GameMakeColor(255, 220, 60, 255);
static const Color MAP_COLOR_RALLY = GameMakeColor(110, 240, 110, 255);
static const Color MAP_COLOR_ROUTE = GameMakeColor(90, 220, 255, 255);
static const Color MAP_COLOR_WAYPOINT = GameMakeColor(220, 220, 220, 255);
static const Color MAP_COLOR_AI_AREA = GameMakeColor(255, 150, 50, 255);
static const Color MAP_COLOR_AREA = GameMakeColor(230, 110, 230, 255);

static Bool contains(const AsciiString& text, const char* part)
{
	return strstr(text.str(), part) != nullptr;
}

//-------------------------------------------------------------------------------------------------
static Bool isApproachPathLabel(const AsciiString& label)
{
	return label.startsWith("Center") || label.startsWith("Flank") || label.startsWith("Backdoor") || label.startsWith("Coop");
}

//-------------------------------------------------------------------------------------------------
static Bool isCoopWaypoint(const Waypoint& way)
{
	return way.getName().startsWith("Coop") || way.getName().startsWith("Player_")
		|| isApproachPathLabel(way.getPathLabel1()) || isApproachPathLabel(way.getPathLabel2()) || isApproachPathLabel(way.getPathLabel3());
}

//-------------------------------------------------------------------------------------------------
static Bool isCoopArea(const PolygonTrigger& area)
{
	const AsciiString& name = area.getTriggerName();
	return contains(name, "Coop") || contains(name, "Perimeter") || contains(name, "CombatZone");
}

//-------------------------------------------------------------------------------------------------
static Color getWaypointColor(const Waypoint& way)
{
	const AsciiString& name = way.getName();
	if (contains(name, "Rally"))
		return MAP_COLOR_RALLY;
	if (name.startsWith("Coop_Player") || name.startsWith("Player_"))
		return MAP_COLOR_START;
	if (name.startsWith("CoopAI") || isApproachPathLabel(way.getPathLabel1()) || isApproachPathLabel(way.getPathLabel2()))
		return MAP_COLOR_ROUTE;
	return MAP_COLOR_WAYPOINT;
}

//-------------------------------------------------------------------------------------------------
static Bool toScreen(Real x, Real y, ICoord2D& pixel)
{
	Coord3D pos;
	pos.x = x;
	pos.y = y;
	pos.z = TheTerrainLogic->getGroundHeight(x, y);
	return TheTacticalView->worldToScreen(&pos, &pixel);
}

//-------------------------------------------------------------------------------------------------
/// A line on the ground. Only the pieces with both ends on the screen are drawn.
static void drawGroundLine(Real x1, Real y1, Real x2, Real y2, Color color)
{
	const Real length = sqrtf(sqr(x2 - x1) + sqr(y2 - y1));
	const Int numSegments = std::clamp((Int)(length / SEGMENT_LENGTH) + 1, 1, MAX_SEGMENTS);
	ICoord2D from;
	Bool isFromOnScreen = toScreen(x1, y1, from);
	for (Int i = 1; i <= numSegments; ++i)
	{
		const Real t = (Real)i / numSegments;
		ICoord2D to;
		const Bool isToOnScreen = toScreen(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, to);
		if (isFromOnScreen && isToOnScreen)
			TheDisplay->drawLine(from.x, from.y, to.x, to.y, 2.0f, color);
		from = to;
		isFromOnScreen = isToOnScreen;
	}
}

//-------------------------------------------------------------------------------------------------
static void drawLabel(const AsciiString& text, Real x, Real y, Color color, Int charWidth)
{
	ICoord2D pixel;
	if (s_showNames && toScreen(x, y, pixel))
		drawText(text, pixel.x + 6, pixel.y - s_font->height / 2, NAME_CHARS * charWidth, color);
}

//-------------------------------------------------------------------------------------------------
static void drawAreas(Int charWidth)
{
	for (PolygonTrigger* area = PolygonTrigger::getFirstPolygonTrigger(); area; area = area->getNext())
	{
		const Int numPoints = area->getNumPoints();
		if (numPoints < 2 || area->isWaterArea() || (s_areaMode == SHOW_COOP && !isCoopArea(*area)))
			continue;
		const Color color = area->getTriggerName().startsWith("CoopAI") ? MAP_COLOR_AI_AREA : MAP_COLOR_AREA;
		Real sumX = 0.0f;
		Real sumY = 0.0f;
		for (Int i = 0; i < numPoints; ++i)
		{
			const ICoord3D* from = area->getPoint(i);
			const ICoord3D* to = area->getPoint((i + 1) % numPoints);
			drawGroundLine((Real)from->x, (Real)from->y, (Real)to->x, (Real)to->y, color);
			sumX += from->x;
			sumY += from->y;
		}
		drawLabel(area->getTriggerName(), sumX / numPoints, sumY / numPoints, color, charWidth);
	}
}

//-------------------------------------------------------------------------------------------------
static void drawWaypoints(Int charWidth)
{
	for (Waypoint* way = TheTerrainLogic->getFirstWaypoint(); way; way = way->getNext())
	{
		if (s_waypointMode == SHOW_COOP && !isCoopWaypoint(*way))
			continue;
		const Color color = getWaypointColor(*way);
		const Coord3D* pos = way->getLocation();
		for (Int i = 0; i < way->getNumLinks(); ++i)
		{
			const Waypoint* link = way->getLink(i);
			if (link)
				drawGroundLine(pos->x, pos->y, link->getLocation()->x, link->getLocation()->y, color);
		}

		ICoord2D pixel;
		if (!toScreen(pos->x, pos->y, pixel))
			continue;
		TheDisplay->drawFillRect(pixel.x - 3, pixel.y - 3, 7, 7, color);
		TheDisplay->drawOpenRect(pixel.x - 3, pixel.y - 3, 7, 7, 1.0f, PANEL_COLOR_SHADOW);

		AsciiString text = way->getName();
		const AsciiString* labels[] = { &way->getPathLabel1(), &way->getPathLabel2(), &way->getPathLabel3() };
		for (size_t i = 0; i < ARRAY_SIZE(labels); ++i)
		{
			if (labels[i]->isEmpty())
				continue;
			text.concat(" [");
			text.concat(*labels[i]);
			text.concat("]");
		}
		drawLabel(text, pos->x, pos->y, color, charWidth);
	}
}

//-------------------------------------------------------------------------------------------------
static void drawMapPoints(Int charWidth)
{
	if (!TheTacticalView || !TheTerrainLogic)
		return;
	if (s_areaMode != SHOW_OFF)
		drawAreas(charWidth);
	if (s_waypointMode != SHOW_OFF)
		drawWaypoints(charWidth);
}

//-------------------------------------------------------------------------------------------------
static void drawLegendLine(const char* text, Color color, Int x, Int& y, Int charWidth)
{
	TheDisplay->drawFillRect(x, y + 3, 7, 7, color);
	drawText(text, x + 12, y, 40 * charWidth, PANEL_COLOR_TEXT);
	y += getRowHeight();
}

//-------------------------------------------------------------------------------------------------
static void drawMapPointsView(Int x, Int y, Int charWidth)
{
	const Int width = 44 * charWidth;
	const Int rowHeight = getRowHeight();
	drawBackground(x, y, width, 10 * rowHeight + 2 * MARGIN);
	x += MARGIN;
	y += MARGIN;

	AsciiString text;
	text.format("Waypoints: %s", s_showModeNames[s_waypointMode]);
	drawButton(text, x, y, 20 * charWidth, ACTION_NEXT_WAYPOINT_MODE, 0, s_waypointMode != SHOW_OFF);
	text.format("Areas: %s", s_showModeNames[s_areaMode]);
	drawButton(text, x + 21 * charWidth, y, 20 * charWidth, ACTION_NEXT_AREA_MODE, 0, s_areaMode != SHOW_OFF);
	y += rowHeight;
	drawButton(s_showNames ? "Names: On" : "Names: Off", x, y, 20 * charWidth, ACTION_TOGGLE_NAMES, 0, s_showNames);
	y += rowHeight;

	drawText("Coop: start and AI waypoints, approach paths,", x, y, 42 * charWidth, PANEL_COLOR_DIM);
	y += rowHeight;
	drawText("perimeters and combat zones", x, y, 42 * charWidth, PANEL_COLOR_DIM);
	y += rowHeight;
	drawLegendLine("Start waypoint", MAP_COLOR_START, x, y, charWidth);
	drawLegendLine("Rally waypoint", MAP_COLOR_RALLY, x, y, charWidth);
	drawLegendLine("Approach path [labels]", MAP_COLOR_ROUTE, x, y, charWidth);
	drawLegendLine("Other waypoint", MAP_COLOR_WAYPOINT, x, y, charWidth);
	drawLegendLine("Area made for the AI while the game runs", MAP_COLOR_AI_AREA, x, y, charWidth);
	drawLegendLine("Area of the map", MAP_COLOR_AREA, x, y, charWidth);
}

//-------------------------------------------------------------------------------------------------
void draw()
{
	if (!CoopDebug::isEnabled())
	{
		if (!s_strings.empty() || !s_buttons.empty())
			clear();
		return;
	}

	s_buttons.clear();
	s_numUsedStrings = 0;
	s_region.lo.x = s_region.lo.y = s_region.hi.x = s_region.hi.y = 0;
	if (s_isHidden)
		return;

	if (!s_font)
		s_font = TheFontLibrary->getFont("Arial", TheGlobalLanguageData->adjustFontSize(8), FALSE);
	if (!s_font)
		return;

	// Below the messages in the upper left corner.
	const Int charWidth = std::max(5, s_font->height / 2);
	const Int x = 10;
	Int y = (Int)TheDisplay->getHeight() * 15 / 100;
	const Int rowHeight = getRowHeight();

	// Under the panel.
	drawMapPoints(charWidth);

	s_region.lo.x = x;
	s_region.lo.y = y;
	drawBackground(x, y, 70 * charWidth, rowHeight + 2);
	drawButton("Cheats", x + 2, y + 2, 10 * charWidth, ACTION_TOGGLE_VIEW, VIEW_CHEATS, s_view == VIEW_CHEATS);
	drawButton("Enemy teams", x + 2 + 11 * charWidth, y + 2, 15 * charWidth, ACTION_TOGGLE_VIEW, VIEW_TEAMS, s_view == VIEW_TEAMS);
	drawButton("Settings", x + 2 + 27 * charWidth, y + 2, 11 * charWidth, ACTION_TOGGLE_VIEW, VIEW_SETTINGS, s_view == VIEW_SETTINGS);
	drawButton("Map points", x + 2 + 39 * charWidth, y + 2, 12 * charWidth, ACTION_TOGGLE_VIEW, VIEW_MAP_POINTS, s_view == VIEW_MAP_POINTS);
	drawText("Ctrl+D: hide", x + 2 + 52 * charWidth, y + 4, 17 * charWidth, PANEL_COLOR_DIM);
	y += rowHeight + 4;

	if (s_view == VIEW_CHEATS)
		drawCheats(x, y, charWidth);
	else if (s_view == VIEW_TEAMS)
		drawTeams(x, y, charWidth);
	else if (s_view == VIEW_SETTINGS)
		drawSettings(x, y, charWidth);
	else if (s_view == VIEW_MAP_POINTS)
		drawMapPointsView(x, y, charWidth);
}

//-------------------------------------------------------------------------------------------------
static void killSelected()
{
	const DrawableList* drawables = TheInGameUI->getAllSelectedDrawables();
	for (DrawableListCIt it = drawables->begin(); it != drawables->end(); ++it)
	{
		const Object* obj = *it ? (*it)->getObject() : nullptr;
		if (obj)
			CoopDebug::sendCheat(CoopDebug::CHEAT_KILL_OBJECT, obj->getID());
	}
}

//-------------------------------------------------------------------------------------------------
// All sides, then one side after the other.
static void selectNextSide()
{
	std::vector<AsciiString> sideNames;
	for (size_t i = 0; i < s_reports.size(); ++i)
	{
		if (std::find(sideNames.begin(), sideNames.end(), s_reports[i].sideName) == sideNames.end())
			sideNames.push_back(s_reports[i].sideName);
	}
	std::sort(sideNames.begin(), sideNames.end());

	if (s_sideName.isNotEmpty())
	{
		std::vector<AsciiString>::iterator it = std::find(sideNames.begin(), sideNames.end(), s_sideName);
		if (it != sideNames.end())
			++it;
		s_sideName = it != sideNames.end() ? *it : AsciiString::TheEmptyString;
	}
	else if (!sideNames.empty())
	{
		s_sideName = sideNames.front();
	}
}

//-------------------------------------------------------------------------------------------------
static void onClick(const ICoord2D& pos)
{
	for (size_t i = 0; i < s_buttons.size(); ++i)
	{
		const Button button = s_buttons[i];
		if (!isInside(button.region, pos))
			continue;

		switch (button.action)
		{
			case ACTION_TOGGLE_VIEW:
				s_view = s_view == button.value ? VIEW_NONE : (View)button.value;
				s_reportsTime = 0;
				break;
			case ACTION_CHEAT:
				CoopDebug::sendCheat((CoopDebug::Cheat)button.value);
				break;
			case ACTION_KILL_SELECTED:
				killSelected();
				break;
			case ACTION_NEXT_FILTER:
				s_filter = (Filter)((s_filter + 1) % FILTER_COUNT);
				s_scroll = 0;
				break;
			case ACTION_NEXT_SIDE:
				selectNextSide();
				s_scroll = 0;
				break;
			case ACTION_NEXT_WAYPOINT_MODE:
				s_waypointMode = (ShowMode)((s_waypointMode + 1) % SHOW_COUNT);
				break;
			case ACTION_NEXT_AREA_MODE:
				s_areaMode = (ShowMode)((s_areaMode + 1) % SHOW_COUNT);
				break;
			case ACTION_TOGGLE_NAMES:
				s_showNames = !s_showNames;
				break;
		}
		return;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool acceptsMouse()
{
	return !s_isHidden && TheInGameUI && TheInGameUI->getInputEnabled() && !TheInGameUI->isQuitMenuVisible()
		&& !(TheShell && TheShell->isShellActive());
}

//-------------------------------------------------------------------------------------------------
static Bool handleInput(const GameMessage* msg)
{
	// The release belongs to the panel if the press did, wherever the mouse is by then.
	static Bool s_isLeftPressed = FALSE;
	static Bool s_isRightPressed = FALSE;
	static Bool s_isKeyPressed = FALSE;

	const GameMessage::Type type = msg->getType();
	switch (type)
	{
		case GameMessage::MSG_RAW_KEY_DOWN:
		{
			const Int modifiers = msg->getArgument(1)->integer & KEY_STATE_MODIFIERS;
			const Bool isControlOnly = (modifiers & KEY_STATE_CONTROL) != 0 && (modifiers & ~KEY_STATE_CONTROL) == 0;
			if (msg->getArgument(0)->integer != KEY_D || !isControlOnly)
				return FALSE;
			if (!s_isKeyPressed)
				s_isHidden = !s_isHidden;
			s_isKeyPressed = TRUE;
			return TRUE;
		}
		case GameMessage::MSG_RAW_KEY_UP:
		{
			if (msg->getArgument(0)->integer != KEY_D || !s_isKeyPressed)
				return FALSE;
			s_isKeyPressed = FALSE;
			return TRUE;
		}
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
			s_isLeftPressed = acceptsMouse() && isInside(s_region, msg->getArgument(0)->pixel);
			if (s_isLeftPressed)
				onClick(msg->getArgument(0)->pixel);
			return s_isLeftPressed;
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK:
			s_isRightPressed = acceptsMouse() && isInside(s_region, msg->getArgument(0)->pixel);
			return s_isRightPressed;
		case GameMessage::MSG_RAW_MOUSE_LEFT_DRAG:
			return s_isLeftPressed;
		case GameMessage::MSG_RAW_MOUSE_RIGHT_DRAG:
			return s_isRightPressed;
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			const Bool wasPressed = s_isLeftPressed;
			s_isLeftPressed = FALSE;
			return wasPressed;
		}
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
		{
			const Bool wasPressed = s_isRightPressed;
			s_isRightPressed = FALSE;
			return wasPressed;
		}
		case GameMessage::MSG_RAW_MOUSE_WHEEL:
			if (s_view != VIEW_TEAMS || !acceptsMouse() || !isInside(s_region, msg->getArgument(0)->pixel))
				return FALSE;
			s_scroll += msg->getArgument(1)->real > 0 ? -3 : 3;
			return TRUE;
		default:
			return FALSE;
	}
}

}

//-------------------------------------------------------------------------------------------------
GameMessageDisposition CoopDebugPanelTranslator::translateGameMessage(const GameMessage* msg)
{
	if (!CoopDebug::isEnabled())
		return KEEP_MESSAGE;
	return CoopDebugPanel::handleInput(msg) ? DESTROY_MESSAGE : KEEP_MESSAGE;
}

#endif // ENABLE_COOP_CAMPAIGN
