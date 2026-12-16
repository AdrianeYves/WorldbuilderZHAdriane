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

// FILE: Money.h ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
// Project:    RTS3
//
// File name:  Money.h
//
// Created:    Steven Johnson, October 2001
//
// Desc:			 @todo
//
//-----------------------------------------------------------------------------

#pragma once
#include "Common/GameDefines.h"

#include "Common/Debug.h"
#include "Common/Snapshot.h"

class AudioEventRTS;

// ----------------------------------------------------------------------------------------------
/**
	How much "money" (Tiberium, Gems, Magic Resource Boxes, whatever) the Player has.
	This is currently a Very Simple Class but is encapsulated
	in anticipation of future expansion.
*/
class Money : public Snapshot
{

public:

	Money() : m_playerIndex(0)
	{
		init();
	}

	void init()
	{
#if ENABLE_COOP_CAMPAIGN
		// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
		m_nextInPool = nullptr;
#endif
		setStartingCash(0);
	}

#if ENABLE_COOP_CAMPAIGN
	// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
	/// Includes the money of everybody in the same pool.
#endif
	UnsignedInt countMoney() const
	{
#if ENABLE_COOP_CAMPAIGN
		// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
		UnsignedInt money = m_money;
		for (const Money* other = m_nextInPool; other && other != this; other = other->m_nextInPool)
			money += other->m_money;
		return money;
#else
		return m_money;
#endif
	}

#if ENABLE_COOP_CAMPAIGN
	// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
	/// Only the part of the pool that belongs to this player. Same as countMoney() if there is no pool.
	UnsignedInt countOwnMoney() const { return m_money; }

	/// Shares the money with the other one, and with everybody who is in its pool already. Must not be in a
	/// pool yet. Everybody in a pool can spend all of its money. A withdrawal takes the own money first.
	void joinPool(Money& other);

	/// Stops sharing. The own money stays in the pool. Does nothing if there is no pool.
	void leavePool();
#endif

	/// returns the actual amount withdrawn, which may be less than you want. (sorry, can't go into debt...)
	UnsignedInt withdraw(UnsignedInt amountToWithdraw, Bool playSound = TRUE);
	void deposit(UnsignedInt amountToDeposit, Bool playSound = TRUE, Bool trackIncome = TRUE);

	void setStartingCash(UnsignedInt amount);
	void updateIncomeBucket();
	UnsignedInt getCashPerMinute() const;

	void setPlayerIndex(Int ndx) { m_playerIndex = ndx; }

  static void parseMoneyAmount( INI *ini, void *instance, void *store, const void* userData );

  // Does the amount of this == the amount of that (compare everything except m_playerIndex)
  Bool amountEqual( const Money & that ) const
  {
    return m_money == that.m_money;
  }

protected:

	void triggerAudioEvent(const AudioEventRTS& audioEvent);

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	UnsignedInt m_money;	///< amount of money
#if ENABLE_COOP_CAMPAIGN
	// TheSuperHackers @feature AdrianeYves 16/12/2026 Shared money of coop campaigns.
	Money* m_nextInPool;	///< ring of everybody who shares the money, or null if it is not shared
#endif
	Int m_playerIndex;	///< what is my player index?
	UnsignedInt m_incomeBuckets[60];	///< circular buffer of 60 seconds for income tracking
	UnsignedInt m_currentBucket;
	UnsignedInt m_cashPerMinute;
};
