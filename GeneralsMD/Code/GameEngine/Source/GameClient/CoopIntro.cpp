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

// CoopIntro.cpp

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "GameClient/CoopIntro.h"

#include "Common/AudioHandleSpecialValues.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "GameClient/CoopCampaignFile.h"
#include "GameClient/GameText.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/FileTransfer.h"
#include "GameNetwork/NetworkInterface.h"

namespace CoopIntro
{

//-------------------------------------------------------------------------------------------------
/// The single player load screen, which keeps the network connections alive while the movie plays.
class IntroScreen : public SinglePlayerLoadScreen
{
public:
	IntroScreen() : m_lastProgressTime(timeGetTime()) {}

protected:
	virtual Bool isMovieInterrupted() override
	{
		if (TheNetwork)
		{
			// Players that skipped the movie give up on players they have not heard from for a while.
			const UnsignedInt now = timeGetTime();
			if (now - m_lastProgressTime >= PROGRESS_INTERVAL_MS)
			{
				m_lastProgressTime = now;
				TheNetwork->updateLoadProgress(0);
			}
			TheNetwork->liteupdate();
		}
		return SinglePlayerLoadScreen::isMovieInterrupted();
	}

	virtual Bool showsMissionText() const override
	{
		const Mission* mission = TheCampaignManager->getCurrentMission();
		Bool hasText = mission->m_locationNameLabel.isNotEmpty();
		for (Int line = 0; line < MAX_OBJECTIVE_LINES; ++line)
			hasText = hasText || mission->m_missionObjectivesLabel[line].isNotEmpty();
		for (Int unit = 0; unit < MAX_DISPLAYED_UNITS; ++unit)
			hasText = hasText || mission->m_unitNames[unit].isNotEmpty();
		return hasText;
	}

private:
	enum { PROGRESS_INTERVAL_MS = 1000 };

	UnsignedInt m_lastProgressTime;
};

//-------------------------------------------------------------------------------------------------
void play(const AsciiString& mapName)
{
	if (TheGlobalData->m_headless)
		return;

	CampaignManager campaignManager;
	if (!CoopCampaignFile::loadMission(mapName, campaignManager))
		return;

	if (campaignManager.getCurrentMission()->m_movieLabel.isEmpty())
		return;

	// The mission can use labels of its own map.str, which is regularly loaded after the load screen.
	const AsciiString stringFileName = GetStrFileFromMap(mapName);
	const Bool hasStringFile = TheFileSystem->doesFileExist(stringFileName.str());
	if (hasStringFile)
		TheGameText->initMapStringFile(stringFileName);

	TheAudio->removeAudioEvent(AHSV_StopTheMusicFade);
	TheMouse->setVisibility(FALSE);

	{
		CoopCampaignFile::ScopedCampaignManager scopedCampaignManager(campaignManager);
		IntroScreen introScreen;
		introScreen.init(nullptr);
	}

	if (hasStringFile)
		TheGameText->reset();
}

}

#endif // ENABLE_COOP_CAMPAIGN
