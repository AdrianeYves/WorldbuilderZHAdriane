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

// CoopPopup.h
// Large text at the top of the screen for events that all players of a coop map must notice. It looks
// like the message for a mismatch, closes on its own and does not block the mouse.

#pragma once

#include "Common/GameDefines.h"

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Coop campaigns: maps with CoopPlayerN sides played together in LAN games.

class UnicodeString;

namespace CoopPopup
{

enum { DURATION_FRAMES = 10 * LOGICFRAMES_PER_SECOND };

/// Shows the text for DURATION_FRAMES. Replaces the text that is already shown.
void show(const UnicodeString& text);

/// Must be called once in every logic frame.
void update();

void close();

}

#endif // ENABLE_COOP_CAMPAIGN
