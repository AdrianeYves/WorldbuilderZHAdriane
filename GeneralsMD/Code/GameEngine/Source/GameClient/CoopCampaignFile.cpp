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

// CoopCampaignFile.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/CoopCampaignFile.h"

#include "Common/FileSystem.h"
#include "Common/INI.h"
#include "GameNetwork/FileTransfer.h"

namespace CoopCampaignFile
{

static const char* const CAMPAIGN_FILE_NAME = "campaigncoop.ini";

//-------------------------------------------------------------------------------------------------
static AsciiString getCampaignDir(const AsciiString& mapName)
{
	// maps\campaign\mission\mission.map -> maps\campaign
	return GetBasePathFromPath(GetBasePathFromPath(mapName));
}

//-------------------------------------------------------------------------------------------------
Bool loadMission(const AsciiString& mapName, CampaignManager& campaignManager)
{
	const AsciiString campaignDir = getCampaignDir(mapName);
	if (campaignDir.isEmpty())
		return FALSE;

	AsciiString fileName;
	fileName.format("%s\\%s", campaignDir.str(), CAMPAIGN_FILE_NAME);
	if (!TheFileSystem->doesFileExist(fileName.str()))
		return FALSE;

	try
	{
		ScopedCampaignManager scopedCampaignManager(campaignManager);
		INI ini;
		ini.load(fileName, INI_LOAD_OVERWRITE, nullptr);
	}
	catch (...)
	{
		// The campaign file only adds presentation, so the map stays playable without it.
		DEBUG_CRASH(("CoopCampaignFile::loadMission - Unable to read '%s'", fileName.str()));
		return FALSE;
	}

	return campaignManager.setMissionByMap(mapName.str() + campaignDir.getLength() + 1);
}

//-------------------------------------------------------------------------------------------------
AsciiString getNextMap(const AsciiString& mapName)
{
	CampaignManager campaignManager;
	if (!loadMission(mapName, campaignManager) || !campaignManager.gotoNextMission())
		return AsciiString::TheEmptyString;

	AsciiString nextMapName;
	nextMapName.format("%s\\%s", getCampaignDir(mapName).str(), campaignManager.getCurrentMap().str());
	nextMapName.toLower();
	return nextMapName;
}

//-------------------------------------------------------------------------------------------------
static Int clampPercent(Int percent)
{
	return clamp(0, percent, (Int)CoopOptions::MAX_PERCENT);
}

//-------------------------------------------------------------------------------------------------
void loadOptions(const AsciiString& mapName, CoopOptions& options)
{
	static std::string s_mapName;
	static Bool s_hasCampaign = FALSE;
	static CoopOptions s_options;

	if (s_mapName != mapName.str())
	{
		s_mapName = mapName.str();
		CampaignManager campaignManager;
		s_hasCampaign = loadMission(mapName, campaignManager);
		s_options = CoopOptions();
		if (s_hasCampaign)
		{
			const Campaign* campaign = campaignManager.getCurrentCampaign();
			s_options.isCashLocked = campaign->m_disableMoneySelector;
			s_options.isDebugMode = campaign->m_isDebugMode;
			s_options.onHostLeave = (CoopOptions::OnHostLeave)campaign->m_onHostLeave;
			if (campaign->m_scaleEnemies)
			{
				s_options.enemyUnitsPercent = clampPercent(campaign->m_enemyUnitsPerExtraPlayer);
				s_options.enemyMoneyPercent = clampPercent(campaign->m_enemyMoneyPerExtraPlayer);
				s_options.enemyBuildSpeedPercent = clampPercent(campaign->m_enemyBuildSpeedPerExtraPlayer);
			}
		}
	}

	if (!s_hasCampaign)
		return;

	// The difficulty is selected in the lobby.
	const GameDifficulty difficulty = options.difficulty;
	options = s_options;
	options.difficulty = difficulty;
}

}
