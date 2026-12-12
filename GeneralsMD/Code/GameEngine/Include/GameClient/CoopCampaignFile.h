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

#pragma once

#include "Common/AsciiString.h"
#include "GameClient/CampaignManager.h"
#include "GameNetwork/CoopOptions.h"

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

/// Sets the options that the coop campaign of the map defines. Changes nothing if it has no campaign.
/// The file is only read again after another map was asked for, so this is cheap to call often.
void loadOptions(const AsciiString& mapName, CoopOptions& options);

}
