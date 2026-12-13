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

// CoopOptions.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/CoopOptions.h"

const char* const CoopOptions::OnHostLeaveNames[] = { "Defeat", "Continue", nullptr };
static_assert(ARRAY_SIZE(CoopOptions::OnHostLeaveNames) == CoopOptions::ON_HOST_LEAVE_COUNT + 1, "Incorrect array size");

//-------------------------------------------------------------------------------------------------
CoopOptions::CoopOptions()
	: difficulty(DIFFICULTY_NORMAL)
	, isCashLocked(FALSE)
	, enemyUnitsPercent(0)
	, enemyMoneyPercent(0)
	, enemyBuildSpeedPercent(0)
	, isDebugMode(FALSE)
	, onHostLeave(ON_HOST_LEAVE_DEFEAT)
	, isMoneyShared(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
Bool CoopOptions::isDefault() const
{
	return toString() == CoopOptions().toString();
}

//-------------------------------------------------------------------------------------------------
AsciiString CoopOptions::toString() const
{
	AsciiString text;
	text.format("%d,%d,%d,%d,%d", (Int)difficulty, isCashLocked ? 1 : 0,
		enemyUnitsPercent, enemyMoneyPercent, enemyBuildSpeedPercent);
	if (isDebugMode || onHostLeave != ON_HOST_LEAVE_DEFEAT || isMoneyShared)
		text.concat(isDebugMode ? ",1" : ",0");
	if (onHostLeave != ON_HOST_LEAVE_DEFEAT || isMoneyShared)
		text.concat(onHostLeave != ON_HOST_LEAVE_DEFEAT ? ",1" : ",0");
	if (isMoneyShared)
		text.concat(",1");
	return text;
}

//-------------------------------------------------------------------------------------------------
static Bool isValidPercent(Int percent)
{
	return percent >= 0 && percent <= CoopOptions::MAX_PERCENT;
}

//-------------------------------------------------------------------------------------------------
Bool CoopOptions::fromString(const char* text)
{
	Int newDifficulty = DIFFICULTY_NORMAL;
	Int cashLocked = 0;
	Int unitsPercent = 0;
	Int moneyPercent = 0;
	Int buildSpeedPercent = 0;
	Int debugMode = 0;	// Zeros at the end are left out from here on
	Int hostLeave = 0;
	Int moneyShared = 0;
	if (sscanf(text, "%d,%d,%d,%d,%d,%d,%d,%d", &newDifficulty, &cashLocked, &unitsPercent, &moneyPercent, &buildSpeedPercent, &debugMode, &hostLeave, &moneyShared) < 5)
		return FALSE;
	if (newDifficulty < DIFFICULTY_EASY || newDifficulty >= DIFFICULTY_COUNT)
		return FALSE;
	if (!isValidPercent(unitsPercent) || !isValidPercent(moneyPercent) || !isValidPercent(buildSpeedPercent))
		return FALSE;

	difficulty = (GameDifficulty)newDifficulty;
	isCashLocked = cashLocked != 0;
	enemyUnitsPercent = unitsPercent;
	enemyMoneyPercent = moneyPercent;
	enemyBuildSpeedPercent = buildSpeedPercent;
	isDebugMode = debugMode != 0;
	onHostLeave = hostLeave != 0 ? ON_HOST_LEAVE_CONTINUE : ON_HOST_LEAVE_DEFEAT;
	isMoneyShared = moneyShared != 0;
	return TRUE;
}
