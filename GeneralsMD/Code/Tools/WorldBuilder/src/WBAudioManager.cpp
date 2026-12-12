// WBAudioManager.cpp -- see WBAudioManager.h.
#include "StdAfx.h"
#include "WBAudioManager.h"

#include "Common/AudioEventInfo.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameSounds.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"

namespace
{
	// Miles runs its end-of-sound callbacks on its own thread, and for a looping sound that callback
	// appends to the same request list the main thread walks. Hold Miles off while we touch it.
	struct ScopedMilesLock
	{
		ScopedMilesLock()  { AIL_lock(); }
		~ScopedMilesLock() { AIL_unlock(); }
	};

	// AudioManager::update() seats the microphone on the ground via TheTerrainLogic. Back that one
	// query with WB's height map.
	class WBAudioTerrainLogic : public TerrainLogic
	{
	public:
		virtual Real getGroundHeight( Real x, Real y, Coord3D *normal = NULL ) const
		{
			return TheTerrainRenderObject ? TheTerrainRenderObject->getHeightMapHeight( x, y, normal ) : 0.0f;
		}
	};

	// Published only for the scope: shared engine code treats a non-NULL TheTerrainLogic as "the game
	// is running" (see WBParticleRuntime::tick), so it must not stay installed. The shim is never
	// deleted, because it was never init()ed.
	struct ScopedTerrainLogic
	{
		TerrainLogic *m_saved;
		ScopedTerrainLogic() : m_saved( TheTerrainLogic )
		{
			static WBAudioTerrainLogic *shim = NULL;
			if (shim == NULL)
			{
				shim = new WBAudioTerrainLogic;
			}
			TheTerrainLogic = shim;
		}
		~ScopedTerrainLogic() { TheTerrainLogic = m_saved; }
	};

	class WBSoundManager : public SoundManager
	{
	public:
		WBSoundManager()
		{
			m_num2DSamples = 0;		// filled in by the first addAudioEvent()
			m_num3DSamples = 0;
			reset();
		}

		// SoundManager::canPlayNow() without the shroud test, which needs a local player.
		virtual Bool canPlayNow( AudioEventRTS *event )
		{
			const AudioEventInfo *info = event->getAudioEventInfo();
			const Bool positional = event->isPositionalAudio();

			if (positional && !BitIsSet( info->m_type, ST_GLOBAL ) && info->m_priority != AP_CRITICAL)
			{
				const Coord3D *pos = event->getCurrentPosition();
				if (pos)
				{
					Coord3D distance = *TheAudio->getListenerPosition();
					distance.sub( pos );
					if (distance.length() >= info->m_maxDistance)
					{
						return FALSE;
					}
				}
			}

			if (violatesVoice( event ))
			{
				return isInterrupting( event );
			}
			if (TheAudio->doesViolateLimit( event ))
			{
				return FALSE;
			}
			if (isInterrupting( event ))
			{
				return TRUE;
			}
			if (positional ? (m_numPlaying3DSamples < m_num3DSamples) : (m_numPlaying2DSamples < m_num2DSamples))
			{
				return TRUE;
			}
			return TheAudio->isPlayingLowerPriority( event );
		}
	};
}

WBAudioManager *TheWBAudio()
{
	return static_cast<WBAudioManager *>( TheAudio );	// WorldBuilder.cpp never creates any other kind
}

void WBAudioManager::init()
{
	MilesAudioManager::init();

	delete m_sound;
	m_sound = new WBSoundManager;
}

void WBAudioManager::update()
{
	if (getDevice() == NULL)
	{
		return;		// no sound hardware, or audio is turned off
	}

	// Each update counts one logic frame off a sound's delay, so don't run faster than the game does.
	const UnsignedInt now = ::GetTickCount();
	if (now - m_lastUpdateTime < 1000 / LOGICFRAMES_PER_SECOND)
	{
		return;
	}
	m_lastUpdateTime = now;

	ScopedMilesLock lock;
	{
		ScopedTerrainLogic terrain;
		AudioManager::update();
	}
	// The rest of MilesAudioManager::update().
	setDeviceListenerPosition();
	processRequestList();
	processPlayingList();
	processFadingList();
	processStoppedList();
}

AudioHandle WBAudioManager::addAudioEvent( const AudioEventRTS *eventToAdd )
{
	if (getDevice() == NULL)
	{
		return AHSV_NoSound;
	}
	ScopedMilesLock lock;
	return MilesAudioManager::addAudioEvent( eventToAdd );
}

Bool WBAudioManager::isCurrentlyPlaying( AudioHandle handle )
{
	if (getDevice() == NULL)
	{
		return FALSE;
	}
	ScopedMilesLock lock;
	return MilesAudioManager::isCurrentlyPlaying( handle );
}

void WBAudioManager::stopEverything()
{
	if (getDevice() == NULL)
	{
		return;
	}
	ScopedMilesLock lock;
	stopAllAudioImmediately();
	removeAllAudioRequests();
}
