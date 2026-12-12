// WBAudioManager.h -- the Miles audio manager as WorldBuilder needs it (View > Listen To Map).
//
// The engine's audio code assumes a running game: it dereferences ThePlayerList, ThePartitionManager
// and TheTerrainLogic, none of which exist in WB. Everything that does so is virtual, so those spots
// are overridden here instead of null-checking them in the engine.
#ifndef WB_AUDIO_MANAGER_H
#define WB_AUDIO_MANAGER_H

#include "MilesAudioDevice/MilesAudioManager.h"

class WBAudioManager : public MilesAudioManager
{
public:
	WBAudioManager() : m_lastUpdateTime(0) {}

	virtual void init();
	virtual void update();
	virtual AudioHandle addAudioEvent( const AudioEventRTS *eventToAdd );
	virtual Bool isCurrentlyPlaying( AudioHandle handle );

	/// Silence and release everything, including sounds that are queued but not started yet.
	/// (stopAudio() only flags voices, and leaves the queue alone.)
	void stopEverything();

protected:
	/// There are no players in WB, so a sound is never "somebody else's".
	virtual Bool shouldPlayLocally( const AudioEventRTS *audioEvent ) { return TRUE; }

private:
	UnsignedInt m_lastUpdateTime;	///< GetTickCount of the last real update()
};

/// TheAudio, as the type WB created it with. NULL until the audio subsystem is up.
WBAudioManager *TheWBAudio();

#endif // WB_AUDIO_MANAGER_H
