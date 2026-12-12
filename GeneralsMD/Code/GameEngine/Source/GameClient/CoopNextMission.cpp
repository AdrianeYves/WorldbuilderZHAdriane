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

// CoopNextMission.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/CoopNextMission.h"

#include "Common/GlobalData.h"
#include "Common/QuotedPrintable.h"
#include "Common/UserPreferences.h"
#include "GameClient/CoopCampaignFile.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/LANAPICallbacks.h"

namespace CoopNextMission
{

enum LanAction
{
	LAN_ACTION_NONE,
	LAN_ACTION_HOST,
	LAN_ACTION_JOIN,
};

static std::string s_nextMapName;
static Bool s_isLanGame = FALSE;
static LanAction s_lanAction = LAN_ACTION_NONE;
static UnsignedInt s_hostIP = 0;

//-------------------------------------------------------------------------------------------------
static void preselectNextMap()
{
	if (!isValidMap(s_nextMapName.c_str(), TRUE))
		return;

	UserPreferences preferences;
	preferences.load(s_isLanGame ? "Network.ini" : "Skirmish.ini");
	preferences["Map"] = AsciiStringToQuotedPrintable(s_nextMapName.c_str());
	preferences.write();
}

//-------------------------------------------------------------------------------------------------
Bool isAvailable()
{
	s_nextMapName.clear();
	s_lanAction = LAN_ACTION_NONE;

	if (!TheCampaignManager->isVictorious())
		return FALSE;

	s_isLanGame = TheGameLogic->isInLanGame();
	if (!s_isLanGame && !TheGameLogic->isInSkirmishGame())
		return FALSE;

	s_nextMapName = CoopCampaignFile::getNextMap(TheGlobalData->m_mapName).str();
	if (s_nextMapName.empty())
		return FALSE;

	// Players that join a LAN game can receive the map from the host.
	const Bool canReceiveMap = s_isLanGame && !TheLAN->AmIHost();
	return canReceiveMap || isValidMap(s_nextMapName.c_str(), TRUE);
}

//-------------------------------------------------------------------------------------------------
UnicodeString getButtonText()
{
	Bool exists = FALSE;
	const UnicodeString text = TheGameText->fetch("GUI:NextMission", &exists);
	return exists ? text : UnicodeString(L"NEXT MISSION");
}

//-------------------------------------------------------------------------------------------------
void start()
{
	preselectNextMap();

	if (s_isLanGame && TheLAN && TheLAN->GetMyGame())
	{
		s_lanAction = TheLAN->AmIHost() ? LAN_ACTION_HOST : LAN_ACTION_JOIN;
		s_hostIP = TheLAN->GetMyGame()->getIP(0);
	}
}

//-------------------------------------------------------------------------------------------------
void updateLanLobby()
{
	if (s_lanAction == LAN_ACTION_NONE)
		return;

	// Wait until the lobby is entirely open and the shell map behind it is loaded.
	if (!TheTransitionHandler->isFinished())
		return;
	if (TheGlobalData->m_shellMapOn && !(TheGameLogic->isInShellGame() && TheGameLogic->getFrame() > 1))
		return;

	if (s_lanAction == LAN_ACTION_HOST)
	{
		s_lanAction = LAN_ACTION_NONE;
		TheLAN->RequestGameCreate(UnicodeString::TheEmptyString, FALSE);
		return;
	}

	LANGameInfo* game = TheLAN->LookupGameByHost(s_hostIP);
	if (game && !game->isGameInProgress() && game->getMap().compareNoCase(s_nextMapName.c_str()) == 0)
	{
		s_lanAction = LAN_ACTION_NONE;
		TheLAN->RequestGameJoin(game);
	}
}

//-------------------------------------------------------------------------------------------------
void cancel()
{
	s_lanAction = LAN_ACTION_NONE;
}

}
