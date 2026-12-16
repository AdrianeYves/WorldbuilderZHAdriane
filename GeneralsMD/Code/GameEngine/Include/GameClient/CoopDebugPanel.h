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

// CoopDebugPanel.h
// On-screen panel for the debug mode of coop campaigns: cheat buttons and a list of the enemy teams.
// It starts as a small bar. Ctrl+D hides and shows all of it.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

#include "Common/MessageStream.h"

namespace CoopDebugPanel
{

/// Must be called once for every drawn frame. Draws nothing unless the debug mode is on.
void draw();

}

/// Gives the panel its mouse and keyboard input before anything else sees it.
class CoopDebugPanelTranslator : public GameMessageTranslator
{
public:
	virtual GameMessageDisposition translateGameMessage(const GameMessage* msg) override;
};

#endif // ENABLE_COOP_CAMPAIGN
