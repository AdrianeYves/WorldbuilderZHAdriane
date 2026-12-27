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

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopCampaignFile.h"

#include "Common/FileSystem.h"
#include "Common/INI.h"
#include "GameNetwork/FileTransfer.h"

namespace CoopCampaignFile
{

static const char* const CAMPAIGN_FILE_NAME = "campaigncoop.ini";
static const char* const MAP_FILE_NAME = "coopmap.ini";

// The settings that a map can override.
static const FieldParse s_mapFieldParseTable[] =
{
	{ "DisableMoneySelector",						INI::parseBool,				nullptr, offsetof(Campaign, m_disableMoneySelector) },
	{ "DebugMode",											INI::parseBool,				nullptr, offsetof(Campaign, m_isDebugMode) },
	{ "ScaleEnemies",										INI::parseBool,				nullptr, offsetof(Campaign, m_scaleEnemies) },
	{ "EnemyUnitsPerExtraPlayer",				INI::parseInt,				nullptr, offsetof(Campaign, m_enemyUnitsPerExtraPlayer) },
	{ "EnemyMoneyPerExtraPlayer",				INI::parseInt,				nullptr, offsetof(Campaign, m_enemyMoneyPerExtraPlayer) },
	{ "EnemyBuildSpeedPerExtraPlayer",	INI::parseInt,				nullptr, offsetof(Campaign, m_enemyBuildSpeedPerExtraPlayer) },
	{ "EnemyBuildingHealthPerExtraPlayer",	INI::parseInt,			nullptr, offsetof(Campaign, m_enemyBuildingHealthPerExtraPlayer) },
	{ "OnHostLeave",									INI::parseIndexList,	CoopOptions::OnHostLeaveNames, offsetof(Campaign, m_onHostLeave) },
	{ "ShareMoney",											INI::parseBool,				nullptr, offsetof(Campaign, m_shareMoney) },
	{ "ShareTechBonuses",								INI::parseBool,				nullptr, offsetof(Campaign, m_shareTechBonuses) },
	{ "RemoveCoopPlayer2IfEmpty",			parsePlayerFlag,	(void*)2, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer3IfEmpty",			parsePlayerFlag,	(void*)3, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer4IfEmpty",			parsePlayerFlag,	(void*)4, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer5IfEmpty",			parsePlayerFlag,	(void*)5, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer6IfEmpty",			parsePlayerFlag,	(void*)6, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer7IfEmpty",			parsePlayerFlag,	(void*)7, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "RemoveCoopPlayer8IfEmpty",			parsePlayerFlag,	(void*)8, offsetof(Campaign, m_removeIfEmptyMask) },
	{ "AllowCoopPlayer2AI",					parseAIType,			(void*)2, 0 },
	{ "AllowCoopPlayer3AI",					parseAIType,			(void*)3, 0 },
	{ "AllowCoopPlayer4AI",					parseAIType,			(void*)4, 0 },
	{ "AllowCoopPlayer5AI",					parseAIType,			(void*)5, 0 },
	{ "AllowCoopPlayer6AI",					parseAIType,			(void*)6, 0 },
	{ "AllowCoopPlayer7AI",					parseAIType,			(void*)7, 0 },
	{ "AllowCoopPlayer8AI",					parseAIType,			(void*)8, 0 },
	{ nullptr,													nullptr,							nullptr, 0 }
};

static Campaign* s_mapSettings = nullptr;	///< receives the settings while a coopmap.ini is read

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
	return std::clamp(percent, 0, (Int)CoopOptions::MAX_PERCENT);
}

//-------------------------------------------------------------------------------------------------
void parsePlayerFlag(INI* ini, void* /*instance*/, void* store, const void* userData)
{
	const char* token = ini->getNextToken();
	const Int playerBit = 1 << ((Int)(intptr_t)userData - 1);
	Int& mask = *(Int*)store;

	if (stricmp(token, "true") == 0 || (stricmp(token, "false") != 0 && INI::scanBool(token)))
		mask |= playerBit;
	else
		mask &= ~playerBit;
}

//-------------------------------------------------------------------------------------------------
void parseAIType(INI* ini, void* instance, void* /*store*/, const void* userData)
{
	const char* token = ini->getNextToken();
	const Int playerBit = 1 << ((Int)(intptr_t)userData - 1);
	Campaign* settings = (Campaign*)instance;

	const Bool isMapAI = stricmp(token, "Map") == 0;
	const Bool isAllowed = isMapAI || stricmp(token, "Skirmish") == 0 || stricmp(token, "true") == 0
		|| (stricmp(token, "false") != 0 && INI::scanBool(token));

	settings->m_allowAIMask &= ~playerBit;
	settings->m_mapAIMask &= ~playerBit;
	if (isAllowed)
		settings->m_allowAIMask |= playerBit;
	if (isMapAI)
		settings->m_mapAIMask |= playerBit;
}

//-------------------------------------------------------------------------------------------------
void parseMapDefinition(INI* ini)
{
	// The block is skipped if it is in any other file.
	if (s_mapSettings)
	{
		ini->initFromINI(s_mapSettings, s_mapFieldParseTable);
		return;
	}
	Campaign* unused = newInstance(Campaign);
	ini->initFromINI(unused, s_mapFieldParseTable);
	deleteInstance(unused);
}

//-------------------------------------------------------------------------------------------------
// Replaces the settings of the campaign that the map sets itself. Returns FALSE if it has no file.
static Bool loadMapSettings(const AsciiString& mapName, Campaign& settings)
{
	AsciiString fileName;
	fileName.format("%s\\%s", GetBasePathFromPath(mapName).str(), MAP_FILE_NAME);
	if (mapName.isEmpty() || !TheFileSystem->doesFileExist(fileName.str()))
		return FALSE;

	s_mapSettings = &settings;
	try
	{
		INI ini;
		ini.load(fileName, INI_LOAD_OVERWRITE, nullptr);
	}
	catch (...)
	{
		DEBUG_CRASH(("CoopCampaignFile::loadMapSettings - Unable to read '%s'", fileName.str()));
	}
	s_mapSettings = nullptr;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void loadOptions(const AsciiString& mapName, CoopOptions& options)
{
	static std::string s_mapName;
	static Bool s_hasSettings = FALSE;
	static CoopOptions s_options;

	if (s_mapName != mapName.str())
	{
		s_mapName = mapName.str();
		CampaignManager campaignManager;
		const Bool hasCampaign = loadMission(mapName, campaignManager);
		Campaign* campaign = hasCampaign ? campaignManager.getCurrentCampaign() : newInstance(Campaign);
		const Bool hasMapSettings = loadMapSettings(mapName, *campaign);
		s_hasSettings = hasCampaign || hasMapSettings;
		s_options = CoopOptions();
		if (s_hasSettings)
		{
			s_options.isCashLocked = campaign->m_disableMoneySelector;
			s_options.isDebugMode = campaign->m_isDebugMode;
			s_options.onHostLeave = (CoopOptions::OnHostLeave)campaign->m_onHostLeave;
			s_options.isMoneyShared = campaign->m_shareMoney;
			s_options.isTechShared = campaign->m_shareTechBonuses;
			s_options.removeIfEmptyMask = campaign->m_removeIfEmptyMask;
			s_options.allowAIMask = campaign->m_allowAIMask;
			s_options.mapAIMask = campaign->m_mapAIMask;
			if (campaign->m_scaleEnemies)
			{
				s_options.enemyUnitsPercent = clampPercent(campaign->m_enemyUnitsPerExtraPlayer);
				s_options.enemyMoneyPercent = clampPercent(campaign->m_enemyMoneyPerExtraPlayer);
				s_options.enemyBuildSpeedPercent = clampPercent(campaign->m_enemyBuildSpeedPerExtraPlayer);
				s_options.enemyBuildingHealthPercent = clampPercent(campaign->m_enemyBuildingHealthPerExtraPlayer);
			}
		}
		if (!hasCampaign)
			deleteInstance(campaign);
	}

	if (!s_hasSettings)
		return;

	// The difficulty is selected in the lobby.
	const GameDifficulty difficulty = options.difficulty;
	options = s_options;
	options.difficulty = difficulty;
}

}

#endif // ENABLE_COOP_CAMPAIGN
