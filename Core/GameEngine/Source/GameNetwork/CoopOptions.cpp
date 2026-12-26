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

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameNetwork/CoopOptions.h"

#include "GameNetwork/NetworkDefs.h"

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
	, isTechShared(TRUE)
	, enemyBuildingHealthPercent(0)
	, removeIfEmptyMask(0)
	, allowAIMask(0)
	, mapAIMask(0)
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

	// Zeros at the end are left out from here on. Options that are on by default are written inverted.
	const Int optionalValues[] = { isDebugMode ? 1 : 0, (Int)onHostLeave, isMoneyShared ? 1 : 0, removeIfEmptyMask, isTechShared ? 0 : 1, enemyBuildingHealthPercent, allowAIMask, mapAIMask };
	Int count = ARRAY_SIZE(optionalValues);
	while (count > 0 && optionalValues[count - 1] == 0)
		--count;
	for (Int i = 0; i < count; ++i)
	{
		AsciiString value;
		value.format(",%d", optionalValues[i]);
		text.concat(value);
	}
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
	Int debugMode = 0;	// Optional from here on
	Int hostLeave = 0;
	Int moneyShared = 0;
	Int newRemoveIfEmptyMask = 0;
	Int techNotShared = 0;
	Int buildingHealthPercent = 0;
	Int newAllowAIMask = 0;
	Int newMapAIMask = 0;
	if (sscanf(text, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", &newDifficulty, &cashLocked, &unitsPercent, &moneyPercent, &buildSpeedPercent, &debugMode, &hostLeave, &moneyShared, &newRemoveIfEmptyMask, &techNotShared, &buildingHealthPercent, &newAllowAIMask, &newMapAIMask) < 5)
		return FALSE;
	if (newDifficulty < DIFFICULTY_EASY || newDifficulty >= DIFFICULTY_COUNT)
		return FALSE;
	if (!isValidPercent(unitsPercent) || !isValidPercent(moneyPercent) || !isValidPercent(buildSpeedPercent) || !isValidPercent(buildingHealthPercent))
		return FALSE;
	if (newRemoveIfEmptyMask < 0 || newRemoveIfEmptyMask >= (1 << MAX_SLOTS))
		return FALSE;
	if (newAllowAIMask < 0 || newAllowAIMask >= (1 << MAX_SLOTS))
		return FALSE;
	if (newMapAIMask < 0 || newMapAIMask >= (1 << MAX_SLOTS))
		return FALSE;

	difficulty = (GameDifficulty)newDifficulty;
	isCashLocked = cashLocked != 0;
	enemyUnitsPercent = unitsPercent;
	enemyMoneyPercent = moneyPercent;
	enemyBuildSpeedPercent = buildSpeedPercent;
	isDebugMode = debugMode != 0;
	onHostLeave = hostLeave != 0 ? ON_HOST_LEAVE_CONTINUE : ON_HOST_LEAVE_DEFEAT;
	isMoneyShared = moneyShared != 0;
	isTechShared = techNotShared == 0;
	enemyBuildingHealthPercent = buildingHealthPercent;
	removeIfEmptyMask = newRemoveIfEmptyMask;
	allowAIMask = newAllowAIMask;
	mapAIMask = newMapAIMask;
	return TRUE;
}

#endif // ENABLE_COOP_CAMPAIGN
