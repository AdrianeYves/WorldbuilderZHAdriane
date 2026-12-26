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

// CoopCampaignFile.h
// Coop campaigns are described by a "campaigncoop.ini" in a folder that groups the maps of the
// campaign. It uses the syntax of Data\INI\Campaign.ini:
//
//   Maps\ChinaCoop\campaigncoop.ini
//   Maps\ChinaCoop\CHI01_Coop\CHI01_Coop.map    (with its own map.ini and map.str)
//   Maps\ChinaCoop\CHI02_Coop\CHI02_Coop.map
//
// The only difference is that the Map field is relative to the folder of the campaigncoop.ini.
//
// Settings for a single map go into a "coopmap.ini" in the folder of the map. Everything that it does
// not set is taken from the campaigncoop.ini. It also works for maps that belong to no campaign:
//
//   CoopMap
//     DisableMoneySelector = No
//     DebugMode = No
//     ScaleEnemies = Yes
//     EnemyUnitsPerExtraPlayer = 50
//     EnemyMoneyPerExtraPlayer = 50
//     EnemyBuildSpeedPerExtraPlayer = 25
//     EnemyBuildingHealthPerExtraPlayer = 0
//     OnHostLeave = Defeat
//     ShareMoney = No
//     ShareTechBonuses = Yes
//     RemoveCoopPlayer2IfEmpty = No    (also for 3 to 8. CoopPlayer1 is the host and never empty)
//     AllowCoopPlayer2AI = No    (also for 3 to 8. No = the lobby offers no computer player for that slot,
//                                 Skirmish = it gets the skirmish AI, Map = the scripts of the map play it)
//   End

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/AsciiString.h"
#include "GameClient/CampaignManager.h"
#include "GameNetwork/CoopOptions.h"

class INI;

namespace CoopCampaignFile
{

/// Makes the given campaign manager the global one while in scope. Coop campaigns are kept out of the
/// regular campaign manager, so they can never replace or change the single player campaigns.
class ScopedCampaignManager
{
public:
	explicit ScopedCampaignManager(CampaignManager& campaignManager) : m_previous(TheCampaignManager) { TheCampaignManager = &campaignManager; }
	~ScopedCampaignManager() { TheCampaignManager = m_previous; }

private:
	ScopedCampaignManager(const ScopedCampaignManager&);
	ScopedCampaignManager& operator=(const ScopedCampaignManager&);

	CampaignManager* m_previous;
};

/// Loads the coop campaign that the map belongs to and makes the mission of the map the current one.
/// Returns FALSE if the map is not part of a coop campaign.
Bool loadMission(const AsciiString& mapName, CampaignManager& campaignManager);

/// Returns the map of the mission that follows the mission of the given map, or an empty string if the
/// map is the last mission or is not part of a coop campaign.
AsciiString getNextMap(const AsciiString& mapName);

/// Sets the options that the coop campaign of the map and the file of the map itself define. Changes
/// nothing if there is neither.
/// The files are only read again after another map was asked for, so this is cheap to call often.
void loadOptions(const AsciiString& mapName, CoopOptions& options);

/// Reads the block "CoopMap" of a coopmap.ini.
void parseMapDefinition(INI* ini);

/// Field parser for a setting that each player has. Sets or clears the bit of the player in an Int. The
/// user data is the number of the player, counted from 1. Accepts True and False as well as Yes and No.
void parsePlayerFlag(INI* ini, void* instance, void* store, const void* userData);

/// Field parser for AllowCoopPlayerNAI: No, Skirmish or Map. Yes is the same as Skirmish. The instance must be
/// a Campaign and the user data is the number of the player, counted from 1.
void parseAIType(INI* ini, void* instance, void* store, const void* userData);

}

#endif // ENABLE_COOP_CAMPAIGN
