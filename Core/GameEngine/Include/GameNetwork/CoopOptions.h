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

// CoopOptions.h
// Options of a coop game that are no regular lobby options. The host owns them and sends them to the
// other players as part of the game options, so everybody plays with the same values even if the
// campaigncoop.ini files differ. Replays store them as well.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"
#include "Common/GameCommon.h"

struct CoopOptions
{
	enum { MAX_PERCENT = 500 };

	CoopOptions();

	/// TRUE if the game plays like it has no coop options at all.
	Bool isDefault() const;

	AsciiString toString() const;

	/// Reads what toString() returned. Returns FALSE (and changes nothing) if the text is not valid.
	Bool fromString(const char* text);

	GameDifficulty difficulty;	///< Same meaning as the difficulty of the single player campaigns
	Bool isCashLocked;					///< The lobby offers no starting cash. The map is expected to hand out the money

	// What the enemies of the players get on top, in percent for each player after the first. 0 is off.
	Int enemyUnitsPercent;				///< more units in every team
	Int enemyMoneyPercent;				///< more starting cash
	Int enemyBuildSpeedPercent;		///< faster production and construction
	Int enemyBuildingHealthPercent;	///< more max health for buildings

	Bool isDebugMode;		///< The players get the debug panel with cheats

	enum OnHostLeave
	{
		ON_HOST_LEAVE_DEFEAT,			///< Everybody loses the mission
		ON_HOST_LEAVE_CONTINUE,		///< The others play on. The map must be made for it

		ON_HOST_LEAVE_COUNT
	};
	static const char* const OnHostLeaveNames[];	///< Names for INI files

	OnHostLeave onHostLeave;

	Bool isMoneyShared;	///< The human players spend from one pool of money

	Bool isTechShared;	///< The human players all get the bonuses of the tech buildings that one of them owns

	/// Bit N-1 is set if the units and buildings that the map places for CoopPlayerN are removed when
	/// nobody plays that side. If it is not set, the map scripts decide what happens with them.
	Int removeIfEmptyMask;

	/// TheSuperHackers @feature AdrianeYves 26/12/2026 Bit N-1 is set if the host can select a computer player for
	/// CoopPlayerN. Off by default.
	Int allowAIMask;

	/// Bit N-1 is set if the scripts of the map play that computer player. If it is not set, it gets the
	/// skirmish AI, see CoopAllyAI. Only has a meaning for the players in allowAIMask.
	Int mapAIMask;
};

#endif // ENABLE_COOP_CAMPAIGN
