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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Money.cpp /////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: Money.cpp
//
// Created:   Steven Johnson, October 2001
//
// Desc:      @todo
//
//-----------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Money.h"

#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"

// ------------------------------------------------------------------------------------------------
UnsignedInt Money::withdraw(UnsignedInt amountToWithdraw, Bool playSound)
{
#if defined(RTS_DEBUG)
	Player* player = ThePlayerList->getNthPlayer(m_playerIndex);
	if (player != nullptr && player->buildsForFree())
		return 0;
#endif

#if ENABLE_COOP_CAMPAIGN
	// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
	const UnsignedInt availableMoney = countMoney();
	if (amountToWithdraw > availableMoney)
		amountToWithdraw = availableMoney;
#else
	if (amountToWithdraw > m_money)
		amountToWithdraw = m_money;
#endif

	if (amountToWithdraw == 0)
		return amountToWithdraw;

	if (playSound)
	{
		triggerAudioEvent(TheAudio->getMiscAudio()->m_moneyWithdrawSound);
	}

#if ENABLE_COOP_CAMPAIGN
	// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
	const UnsignedInt ownAmount = std::min(amountToWithdraw, m_money);
	m_money -= ownAmount;

	UnsignedInt missingAmount = amountToWithdraw - ownAmount;
	for (Money* other = m_nextInPool; missingAmount > 0 && other && other != this; other = other->m_nextInPool)
	{
		const UnsignedInt otherAmount = std::min(missingAmount, other->m_money);
		other->m_money -= otherAmount;
		missingAmount -= otherAmount;
	}
#else
	m_money -= amountToWithdraw;
#endif

	return amountToWithdraw;
}

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
// ------------------------------------------------------------------------------------------------
void Money::joinPool(Money& other)
{
	DEBUG_ASSERTCRASH(m_nextInPool == nullptr && &other != this, ("Money::joinPool - Already in a pool"));

	m_nextInPool = other.m_nextInPool ? other.m_nextInPool : &other;
	other.m_nextInPool = this;
}
#endif

#if ENABLE_COOP_CAMPAIGN
// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
// ------------------------------------------------------------------------------------------------
void Money::leavePool()
{
	if (!m_nextInPool)
		return;

	Money* previous = m_nextInPool;
	while (previous->m_nextInPool != this)
		previous = previous->m_nextInPool;

	previous->m_money += m_money;
	m_money = 0;

	previous->m_nextInPool = m_nextInPool != previous ? m_nextInPool : nullptr;
	m_nextInPool = nullptr;
}
#endif

// ------------------------------------------------------------------------------------------------
void Money::deposit(UnsignedInt amountToDeposit, Bool playSound, Bool trackIncome)
{
	if (amountToDeposit == 0)
		return;

	if (playSound)
	{
		triggerAudioEvent(TheAudio->getMiscAudio()->m_moneyDepositSound);
	}

	if (trackIncome)
	{
		m_incomeBuckets[m_currentBucket] += amountToDeposit;
		m_cashPerMinute += amountToDeposit;
	}

	m_money += amountToDeposit;

	if( amountToDeposit > 0 )
	{
		Player *player = ThePlayerList->getNthPlayer( m_playerIndex );
		if( player )
		{
			player->getAcademyStats()->recordIncome();
		}
	}
}

// ------------------------------------------------------------------------------------------------
void Money::setStartingCash(UnsignedInt amount)
{
	m_money = amount;
	std::fill(m_incomeBuckets, m_incomeBuckets + ARRAY_SIZE(m_incomeBuckets), 0u);
	m_currentBucket = 0u;
	m_cashPerMinute = 0u;
}

// ------------------------------------------------------------------------------------------------
void Money::updateIncomeBucket()
{
	UnsignedInt frame = TheGameLogic->getFrame();
	UnsignedInt nextBucket = (frame / LOGICFRAMES_PER_SECOND) % ARRAY_SIZE(m_incomeBuckets);
	if (nextBucket != m_currentBucket)
	{
		m_cashPerMinute -= m_incomeBuckets[nextBucket];
		m_currentBucket = nextBucket;
		m_incomeBuckets[m_currentBucket] = 0u;
	}
}

// ------------------------------------------------------------------------------------------------
UnsignedInt Money::getCashPerMinute() const
{
	return m_cashPerMinute;
}

void Money::triggerAudioEvent(const AudioEventRTS& audioEvent)
{
	Real volume = TheAudio->getAudioSettings()->m_preferredMoneyTransactionVolume;
	volume *= audioEvent.getVolume();
	if (volume <= 0.0f)
		return;

	//@todo: Do we do this frequently enough that it is a performance hit?
	AudioEventRTS event = audioEvent;
	event.setPlayerIndex(m_playerIndex);
	event.setVolume(volume);
	TheAudio->addAudioEvent(&event);
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void Money::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: TheSuperHackers @tweak Serialize income tracking
	*/
// ------------------------------------------------------------------------------------------------
void Money::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	XferVersion currentVersion = 2;
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// money value
	xfer->xferUnsignedInt( &m_money );

	if (version <= 1)
	{
		setStartingCash(m_money);
	}
	else
	{
		xfer->xferUser(m_incomeBuckets, sizeof(m_incomeBuckets));
		xfer->xferUnsignedInt(&m_currentBucket);

		m_cashPerMinute = std::accumulate(m_incomeBuckets, m_incomeBuckets + ARRAY_SIZE(m_incomeBuckets), 0u);
	}
}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void Money::loadPostProcess()
{

}


// ------------------------------------------------------------------------------------------------
/** Parse a money amount for the ini file. E.g. DefaultStartingMoney = 10000 */
// ------------------------------------------------------------------------------------------------
void Money::parseMoneyAmount( INI *ini, void *instance, void *store, const void* userData )
{
  // Someday, maybe, have multiple fields like Gold:10000 Wood:1000 Tiberian:10
  Money * money = (Money *)store;
	UnsignedInt moneyAmount;
	INI::parseUnsignedInt( ini, instance, &moneyAmount, userData );
	money->setStartingCash(moneyAmount);
}
