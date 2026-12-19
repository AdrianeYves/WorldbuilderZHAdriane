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

// CinematicViewer.cpp

#include "StdAfx.h"
#include "resource.h"
#include "CinematicViewer.h"
#include "WorldBuilderDoc.h"
#include "WHeightMapEdit.h"
#include "wbview3d.h"
#include "WBAudioManager.h"
#include "Common/AudioEventRTS.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DView.h"
#include <map>

#define FRAMES_PER_SECOND		30
#define MAX_RUN_FRAMES			(FRAMES_PER_SECOND*60*30)	///< stops a run after 30 minutes
#define GAME_FOV_DEGREES		50.0f	///< see W3DView::setWidth

/*
	The camera is a W3DView of the game, the same class the game uses for TheTacticalView. Its code is not
	changed. It needs a TheTerrainLogic for the ground height, the map size and the waypoints, so a small
	one is put in place while the camera is used (like WBParticleRuntime does). TheTerrainRenderObject is
	taken away at the same time, because W3DView would otherwise update the terrain of the game display,
	which WorldBuilder doesn't have.
*/

extern Int TheW3DFrameLengthInMsec;

//-------------------------------------------------------------------------------------------------
class CinematicTerrainLogic : public TerrainLogic
{
public:
	BaseHeightMapRenderObjClass *m_terrain;	///< WorldBuilder's terrain, while TheTerrainRenderObject is taken away
	Region3D m_extent;

	CinematicTerrainLogic() : TerrainLogic(), m_terrain(NULL) { m_extent.lo.zero(); m_extent.hi.zero(); }

	virtual Real getGroundHeight( Real x, Real y, Coord3D *normal = NULL ) const
	{
		if (m_terrain != NULL) {
			return m_terrain->getHeightMapHeight(x, y, normal);
		}
		if (normal) {
			normal->x = normal->y = 0.0f;
			normal->z = 1.0f;
		}
		return 0.0f;
	}
	virtual void getExtent( Region3D *extent ) const { *extent = m_extent; }
	virtual void getExtentIncludingBorder( Region3D *extent ) const { *extent = m_extent; }

	/// Takes the waypoints and the size of the current map.
	void load(CWorldBuilderDoc *pDoc)
	{
		deleteWaypoints();
		MapObject *pObj;
		for (pObj = MapObject::getFirstMapObject(); pObj; pObj = pObj->getNext()) {
			if (pObj->isWaypoint()) {
				addWaypoint(pObj);
			}
		}
		Int i;
		for (i = 0; i < pDoc->getNumWaypointLinks(); i++) {
			Int id1, id2;
			pDoc->getWaypointLink(i, &id1, &id2);
			addWaypointLink(id1, id2);
		}

		// Same as W3DTerrainLogic::getExtent, with the first boundary.
		WorldHeightMapEdit *pMap = pDoc->GetHeightMap();
		m_extent.lo.zero();
		m_extent.hi.zero();
		if (pMap && pMap->getNumBoundaries() > 0) {
			ICoord2D boundary;
			pMap->getBoundary(0, &boundary);
			m_extent.hi.x = boundary.x*MAP_XY_FACTOR;
			m_extent.hi.y = boundary.y*MAP_XY_FACTOR;
		}
		m_extent.hi.z = 255*MAP_HEIGHT_SCALE;
	}
};

static CinematicTerrainLogic *s_terrainLogic = NULL;	// never deleted, like the shims of WBParticleRuntime
static W3DView *s_camera = NULL;

/// Puts the small terrain logic in place for as long as it exists.
struct CinematicScope
{
	TerrainLogic *m_savedLogic;
	BaseHeightMapRenderObjClass *m_savedTerrain;
	CinematicScope() : m_savedLogic(TheTerrainLogic), m_savedTerrain(TheTerrainRenderObject)
	{
		if (s_terrainLogic == NULL) {
			s_terrainLogic = new CinematicTerrainLogic;
		}
		s_terrainLogic->m_terrain = m_savedTerrain;
		TheTerrainLogic = s_terrainLogic;
		TheTerrainRenderObject = NULL;
	}
	~CinematicScope()
	{
		TheTerrainLogic = m_savedLogic;
		TheTerrainRenderObject = m_savedTerrain;
	}
};

/// Sets the projection of the game for a window of this size.
static void setGameProjection(CameraClass *pCamera, Int width, Int height)
{
	if (height < 1) height = 1;
	pCamera->Set_Aspect_Ratio((Real)width/(Real)height);
	pCamera->Set_View_Plane(DEG_TO_RADF(GAME_FOV_DEGREES), -1);
}

//-------------------------------------------------------------------------------------------------
static Bool isCameraAction(Int type)
{
	switch (type) {
		case ScriptAction::MOVE_CAMERA_TO:
		case ScriptAction::MOVE_CAMERA_ALONG_WAYPOINT_PATH:
		case ScriptAction::SETUP_CAMERA:
		case ScriptAction::ZOOM_CAMERA:
		case ScriptAction::PITCH_CAMERA:
		case ScriptAction::ROTATE_CAMERA:
		case ScriptAction::RESET_CAMERA:
		case ScriptAction::CAMERA_MOD_LOOK_TOWARD:
		case ScriptAction::CAMERA_MOD_FINAL_LOOK_TOWARD:
		case ScriptAction::CAMERA_MOD_FREEZE_ANGLE:
		case ScriptAction::CAMERA_MOD_SET_FINAL_ZOOM:
		case ScriptAction::CAMERA_MOD_SET_FINAL_PITCH:
		case ScriptAction::CAMERA_MOD_SET_FINAL_SPEED_MULTIPLIER:
		case ScriptAction::CAMERA_MOD_SET_ROLLING_AVERAGE:
		case ScriptAction::CAMERA_LOOK_TOWARD_WAYPOINT:
		case ScriptAction::CAMERA_LOOK_TOWARD_OBJECT:
		case ScriptAction::CAMERA_FOLLOW_NAMED:
		case ScriptAction::CAMERA_SET_DEFAULT:
			return true;
	}
	return false;
}

static AsciiString getParmString(ScriptAction *pAction, Int ndx)
{
	Parameter *pParm = pAction->getParameter(ndx);
	return pParm ? pParm->getString() : AsciiString::TheEmptyString;
}
static Real getParmReal(ScriptAction *pAction, Int ndx)
{
	Parameter *pParm = pAction->getParameter(ndx);
	return pParm ? pParm->getReal() : 0.0f;
}
static Int getParmInt(ScriptAction *pAction, Int ndx)
{
	Parameter *pParm = pAction->getParameter(ndx);
	return pParm ? pParm->getInt() : 0;
}

/// Location of a named unit. Units don't move in WorldBuilder, so this is where it is placed.
static Bool findUnit(const AsciiString& name, Coord3D *pPos)
{
	MapObject *pObj;
	for (pObj = MapObject::getFirstMapObject(); pObj; pObj = pObj->getNext()) {
		Bool exists;
		AsciiString objName = pObj->getProperties()->getAsciiString(TheKey_objectName, &exists);
		if (exists && objName == name) {
			*pPos = *pObj->getLocation();
			return true;
		}
	}
	return false;
}

/// Does what ScriptActions does with a camera action, with the same conversions. Returns false if the
/// waypoint or unit was not found.
static Bool doCameraAction(ScriptAction *pAction)
{
	W3DView *view = s_camera;
	Waypoint *way = NULL;
	Coord3D pos;
	switch (pAction->getActionType()) {
		case ScriptAction::MOVE_CAMERA_TO:
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			if (way == NULL) return false;
			pos = *way->getLocation();
			view->moveCameraTo(&pos, getParmReal(pAction, 1)*1000, getParmReal(pAction, 2)*1000, true, getParmReal(pAction, 3)*1000.0f, getParmReal(pAction, 4)*1000.0f);
			return true;
		case ScriptAction::MOVE_CAMERA_ALONG_WAYPOINT_PATH:
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			if (way == NULL) return false;
			view->moveCameraAlongWaypointPath(way, getParmReal(pAction, 1)*1000, getParmReal(pAction, 2)*1000, true, getParmReal(pAction, 3)*1000.0f, getParmReal(pAction, 4)*1000.0f);
			return true;
		case ScriptAction::SETUP_CAMERA:
		{
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			Waypoint *lookAt = s_terrainLogic->getWaypointByName(getParmString(pAction, 3));
			if (way == NULL || lookAt == NULL) return false;
			pos = *way->getLocation();
			Coord3D destination = *lookAt->getLocation();
			view->moveCameraTo(&pos, 0, 0, true, 0.0f, 0.0f);
			view->cameraModLookToward(&destination);
			view->cameraModFinalPitch(getParmReal(pAction, 2), 0.0f, 0.0f);
			view->cameraModFinalZoom(getParmReal(pAction, 1), 0.0f, 0.0f);
			return true;
		}
		case ScriptAction::ZOOM_CAMERA:
			view->zoomCamera(getParmReal(pAction, 0), getParmReal(pAction, 1)*1000.0f, getParmReal(pAction, 2)*1000.0f, getParmReal(pAction, 3)*1000.0f);
			return true;
		case ScriptAction::PITCH_CAMERA:
			view->pitchCamera(getParmReal(pAction, 0), getParmReal(pAction, 1)*1000.0f, getParmReal(pAction, 2)*1000.0f, getParmReal(pAction, 3)*1000.0f);
			return true;
		case ScriptAction::ROTATE_CAMERA:
			view->rotateCamera(getParmReal(pAction, 0), getParmReal(pAction, 1)*1000.0f, getParmReal(pAction, 2)*1000.0f, getParmReal(pAction, 3)*1000.0f);
			return true;
		case ScriptAction::RESET_CAMERA:
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			if (way == NULL) return false;
			pos = *way->getLocation();
			view->resetCamera(&pos, getParmReal(pAction, 1)*1000, getParmReal(pAction, 2)*1000.0f, getParmReal(pAction, 3)*1000.0f);
			return true;
		case ScriptAction::CAMERA_MOD_LOOK_TOWARD:
		case ScriptAction::CAMERA_MOD_FINAL_LOOK_TOWARD:
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			if (way == NULL) return false;
			pos = *way->getLocation();
			if (pAction->getActionType() == ScriptAction::CAMERA_MOD_LOOK_TOWARD) {
				view->cameraModLookToward(&pos);
			} else {
				view->cameraModFinalLookToward(&pos);
			}
			return true;
		case ScriptAction::CAMERA_MOD_FREEZE_ANGLE:
			view->cameraModFreezeAngle();
			return true;
		case ScriptAction::CAMERA_MOD_SET_FINAL_ZOOM:
			view->cameraModFinalZoom(getParmReal(pAction, 0), getParmReal(pAction, 1), getParmReal(pAction, 2));
			return true;
		case ScriptAction::CAMERA_MOD_SET_FINAL_PITCH:
			view->cameraModFinalPitch(getParmReal(pAction, 0), getParmReal(pAction, 1), getParmReal(pAction, 2));
			return true;
		case ScriptAction::CAMERA_MOD_SET_FINAL_SPEED_MULTIPLIER:
			view->cameraModFinalTimeMultiplier(getParmInt(pAction, 0));
			return true;
		case ScriptAction::CAMERA_MOD_SET_ROLLING_AVERAGE:
			view->cameraModRollingAverage(getParmInt(pAction, 0));
			return true;
		case ScriptAction::CAMERA_LOOK_TOWARD_WAYPOINT:
			way = s_terrainLogic->getWaypointByName(getParmString(pAction, 0));
			if (way == NULL) return false;
			view->rotateCameraTowardPosition(way->getLocation(), getParmReal(pAction, 1)*1000.0f, getParmReal(pAction, 2)*1000.0f, getParmReal(pAction, 3)*1000.0f, getParmInt(pAction, 4));
			return true;
		case ScriptAction::CAMERA_LOOK_TOWARD_OBJECT:
			// The game keeps looking at the unit while it moves, here it stands still.
			if (!findUnit(getParmString(pAction, 0), &pos)) return false;
			view->rotateCameraTowardPosition(&pos, getParmReal(pAction, 1)*1000.0f, getParmReal(pAction, 3)*1000.0f, getParmReal(pAction, 4)*1000.0f, false);
			return true;
		case ScriptAction::CAMERA_FOLLOW_NAMED:
			if (!findUnit(getParmString(pAction, 0), &pos)) return false;
			pos.z = 0;
			view->lookAt(&pos);
			return true;
		case ScriptAction::CAMERA_SET_DEFAULT:
			view->setDefaultView(getParmReal(pAction, 0), getParmReal(pAction, 1), getParmReal(pAction, 2));
			return true;
	}
	return true;
}

/// ScriptEngine::setFade and updateFades, which are protected there. Same code, same numbers.
struct CinematicFade
{
	Int		m_fade;		///< ScriptEngine::TFade
	Real	m_minFade, m_maxFade, m_curFadeValue;
	Int		m_curFadeFrame, m_fadeFramesIncrease, m_fadeFramesHold, m_fadeFramesDecrease;

	CinematicFade() : m_fade(ScriptEngine::FADE_NONE), m_minFade(0), m_maxFade(0), m_curFadeValue(0),
		m_curFadeFrame(0), m_fadeFramesIncrease(0), m_fadeFramesHold(0), m_fadeFramesDecrease(0) {}

	void setFade(ScriptAction *pAction)
	{
		switch (pAction->getActionType()) {
			default:	m_fade = ScriptEngine::FADE_NONE; return;
			case ScriptAction::CAMERA_FADE_ADD: m_fade = ScriptEngine::FADE_ADD; break;
			case ScriptAction::CAMERA_FADE_SUBTRACT: m_fade = ScriptEngine::FADE_SUBTRACT; break;
			case ScriptAction::CAMERA_FADE_SATURATE: m_fade = ScriptEngine::FADE_SATURATE; break;
			case ScriptAction::CAMERA_FADE_MULTIPLY: m_fade = ScriptEngine::FADE_MULTIPLY; break;
		}
		m_curFadeFrame = 0;
		m_minFade = getParmReal(pAction, 0);
		m_maxFade = getParmReal(pAction, 1);
		m_fadeFramesIncrease = getParmInt(pAction, 2);
		m_fadeFramesHold = getParmInt(pAction, 3);
		m_fadeFramesDecrease = getParmInt(pAction, 4);
		m_curFadeValue = m_minFade;
		if (m_fadeFramesIncrease == 0) {
			updateFades();
		}
	}

	void updateFades()
	{
		m_curFadeFrame++;
		Int fade = m_curFadeFrame;
		Real factor;
		if (fade <= m_fadeFramesIncrease) {
			factor = (Real)m_curFadeFrame/m_fadeFramesIncrease;
			m_curFadeValue = m_minFade + factor*(m_maxFade-m_minFade);
			return;
		}
		fade -= m_fadeFramesIncrease;
		if (fade <= m_fadeFramesHold) {
			m_curFadeValue = m_maxFade;
			return;
		}
		fade -= m_fadeFramesHold;
		if (fade <= m_fadeFramesDecrease) {
			Int divisor = m_fadeFramesDecrease+1;
			if (divisor == 0) divisor = 1;
			factor = (Real)fade/divisor;
			m_curFadeValue = m_maxFade + factor*(m_minFade-m_maxFade);
			return;
		}
		// time is up.
		m_fade = ScriptEngine::FADE_NONE;
	}
};

//-------------------------------------------------------------------------------------------------
/// One playback of a folder, frame by frame, like the script engine runs it.
class CinematicRun
{
public:
	CinematicRun(SidesList& sides, CinematicScriptVec& scripts, Bool record);
	~CinematicRun();
	void setSoundOn(Bool on) { m_soundOn = on; }	///< off while skipping ahead
	Bool step();					///< one frame. Returns false when everything has run.
	Bool hasFired(Int ndx) const { return m_fired[ndx]; }
	Int getFrame() const { return m_frame; }
	Bool isLetterboxed() const { return m_letterbox; }
	const CinematicFade& getFade() const { return m_fade; }
	AsciiString getMissing() const { return m_missing; }

protected:
	SidesList&					m_sides;
	CinematicScriptVec&	m_scripts;
	Bool								m_record;			///< write the frames into m_scripts
	std::vector<Bool>		m_fired;
	std::vector<Bool>		m_enabled;		///< by ENABLE_SCRIPT
	std::vector<Bool>		m_disabled;		///< by DISABLE_SCRIPT
	std::map<AsciiString, Int>	m_timers;		///< frame it expires
	std::map<AsciiString, Bool>	m_flags;
	Int									m_frame;
	Bool								m_letterbox;
	AsciiString					m_missing;		///< waypoints and units that were not found
	CinematicFade				m_fade;
	Bool								m_soundOn;
	Bool								m_playedSound;

	Bool doSoundAction(ScriptAction *pAction);

	Int findScript(const AsciiString& name);
	Bool isEligible(Int ndx);
	Bool checkConditions(Script *pScript);
	void fire(Int ndx, Bool forced);
	void runActions(Script *pScript, Int depth);
	Bool hasPendingTimer();
};

CinematicRun::CinematicRun(SidesList& sides, CinematicScriptVec& scripts, Bool record) :
	m_sides(sides), m_scripts(scripts), m_record(record), m_frame(0), m_letterbox(false),
	m_soundOn(false), m_playedSound(false)
{
	m_fired.resize(scripts.size(), false);
	m_enabled.resize(scripts.size(), false);
	m_disabled.resize(scripts.size(), false);
	if (record) {
		for (size_t i = 0; i < scripts.size(); i++) {
			scripts[i].m_fireFrame = -1;
			scripts[i].m_forced = false;
		}
	}

	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	WbView3d *p3View = pDoc ? pDoc->Get3DView() : NULL;
	CinematicScope scope;
	if (pDoc) {
		s_terrainLogic->load(pDoc);
	}
	if (s_camera == NULL) {
		s_camera = NEW W3DView;
		s_camera->init();
	}
	CPoint size(800, 600);
	if (p3View) {
		size = p3View->getActualWinSize();
	}
	s_camera->View::setWidth(size.x);	// W3DView::setWidth needs the display of the game
	s_camera->View::setHeight(size.y);
	setGameProjection(s_camera->get3DCamera(), size.x, size.y);

	// Like the start of a mission.
	Coord3D pos;
	pos.x = (s_terrainLogic->m_extent.lo.x + s_terrainLogic->m_extent.hi.x)/2;
	pos.y = (s_terrainLogic->m_extent.lo.y + s_terrainLogic->m_extent.hi.y)/2;
	pos.z = 0;
	Waypoint *way = s_terrainLogic->getWaypointByName("InitialCameraPosition");
	if (way) {
		pos = *way->getLocation();
		pos.z = 0;
	}
	s_camera->setDefaultView(TheGlobalData->m_cameraPitch, 0.0f, 1.0f);
	s_camera->lookAt(&pos);
	s_camera->initHeightForMap();
	s_camera->setAngleAndPitchToDefault();
	s_camera->setZoomToDefault();
	s_camera->lookAt(&pos);
	s_camera->forceRedraw();
}

CinematicRun::~CinematicRun()
{
	if (m_playedSound && TheAudio != NULL) {
		TheWBAudio()->stopEverything();
	}
}

/// The sound actions, like doPlaySoundEffect, doSpeechPlay and doMusicTrackChange, always as 2D sounds.
Bool CinematicRun::doSoundAction(ScriptAction *pAction)
{
	const Int type = pAction->getActionType();
	if (type != ScriptAction::PLAY_SOUND_EFFECT && type != ScriptAction::PLAY_SOUND_EFFECT_AT
		&& type != ScriptAction::SOUND_PLAY_NAMED && type != ScriptAction::SPEECH_PLAY
		&& type != ScriptAction::MUSIC_SET_TRACK) {
		return false;
	}
	if (!m_soundOn || TheAudio == NULL) return true;
	AudioEventRTS event(getParmString(pAction, 0));
	event.setAudioEventInfo(TheAudio->findAudioEventInfo(event.getEventName()));
	if (event.getAudioEventInfo() == NULL) return true;
	if (type == ScriptAction::MUSIC_SET_TRACK) {
		TheWBAudio()->stopMusic(getParmInt(pAction, 1) != 0);
		event.setShouldFade(getParmInt(pAction, 2) != 0);
	} else if (type == ScriptAction::SPEECH_PLAY) {
		event.setUninterruptable(getParmInt(pAction, 1) == 0);
	}
	TheWBAudio()->playScriptEvent(&event);
	m_playedSound = true;
	return true;
}

Int CinematicRun::findScript(const AsciiString& name)
{
	for (size_t i = 0; i < m_scripts.size(); i++) {
		if (m_scripts[i].m_script->getName() == name) return i;
	}
	return -1;
}

/// The scripts that are not enabled by another one of the folder run in the order of the folder.
Bool CinematicRun::isEligible(Int ndx)
{
	if (m_fired[ndx] || m_disabled[ndx]) return false;
	if (m_scripts[ndx].m_isTarget) return m_enabled[ndx];
	for (Int i = 0; i < ndx; i++) {
		if (!m_scripts[i].m_isTarget && !m_fired[i] && !m_disabled[i]) return false;
	}
	return true;
}

/// Conditions that WorldBuilder can't know count as true.
Bool CinematicRun::checkConditions(Script *pScript)
{
	OrCondition *pOr = pScript->getOrCondition();
	if (pOr == NULL) return true;
	for (; pOr; pOr = pOr->getNextOrCondition()) {
		Bool all = true;
		for (Condition *pCond = pOr->getFirstAndCondition(); pCond && all; pCond = pCond->getNext()) {
			Parameter *p0 = pCond->getParameter(0);
			AsciiString name = p0 ? p0->getString() : AsciiString::TheEmptyString;
			switch (pCond->getConditionType()) {
				case Condition::CONDITION_FALSE:
					all = false;
					break;
				case Condition::CAMERA_MOVEMENT_FINISHED:
					all = s_camera->isCameraMovementFinished();
					break;
				case Condition::TIMER_EXPIRED:
				{
					std::map<AsciiString, Int>::iterator it = m_timers.find(name);
					all = it != m_timers.end() && m_frame >= it->second;
					break;
				}
				case Condition::FLAG:
				{
					Parameter *p1 = pCond->getParameter(1);
					Bool wanted = p1 ? (p1->getInt() != 0) : true;
					Bool value = false;
					std::map<AsciiString, Bool>::iterator it = m_flags.find(name);
					if (it != m_flags.end()) value = it->second;
					all = (value == wanted);
					break;
				}
				default:
					break;
			}
		}
		if (all) return true;
	}
	return false;
}

void CinematicRun::runActions(Script *pScript, Int depth)
{
	for (ScriptAction *pAction = pScript->getAction(); pAction; pAction = pAction->getNext()) {
		AsciiString name = getParmString(pAction, 0);
		switch (pAction->getActionType()) {
			case ScriptAction::SET_TIMER:
				m_timers[name] = m_frame + getParmInt(pAction, 1);
				break;
			case ScriptAction::SET_MILLISECOND_TIMER:
				m_timers[name] = m_frame + (Int)(getParmReal(pAction, 1)*FRAMES_PER_SECOND + 0.999f);
				break;
			case ScriptAction::SET_FLAG:
				m_flags[name] = getParmInt(pAction, 1) != 0;
				break;
			case ScriptAction::ENABLE_SCRIPT:
			case ScriptAction::DISABLE_SCRIPT:
			{
				Int ndx = findScript(name);
				if (ndx >= 0) {
					Bool enable = pAction->getActionType() == ScriptAction::ENABLE_SCRIPT;
					m_enabled[ndx] = enable;
					m_disabled[ndx] = !enable;
				}
				break;
			}
			case ScriptAction::CALL_SUBROUTINE:
			{
				if (depth > 8) break;
				Int ndx = findScript(name);
				if (ndx >= 0) {
					if (!m_fired[ndx]) {
						m_fired[ndx] = true;
						if (m_record) m_scripts[ndx].m_fireFrame = m_frame;
					}
					runActions(m_scripts[ndx].m_script, depth+1);
				}
				break;
			}
			case ScriptAction::CAMERA_LETTERBOX_BEGIN:
				m_letterbox = true;
				break;
			case ScriptAction::CAMERA_LETTERBOX_END:
				m_letterbox = false;
				break;
			case ScriptAction::CAMERA_FADE_ADD:
			case ScriptAction::CAMERA_FADE_SUBTRACT:
			case ScriptAction::CAMERA_FADE_SATURATE:
			case ScriptAction::CAMERA_FADE_MULTIPLY:
				// WbView3d draws it like W3DStatusCircle does in the game.
				m_fade.setFade(pAction);
				break;
			default:
				if (doSoundAction(pAction)) break;
				if (isCameraAction(pAction->getActionType()) && !doCameraAction(pAction)) {
					if (strstr(m_missing.str(), name.str()) == NULL) {
						if (m_missing.isNotEmpty()) m_missing.concat(", ");
						m_missing.concat(name);
					}
				}
				break;
		}
	}
}

void CinematicRun::fire(Int ndx, Bool forced)
{
	m_fired[ndx] = true;
	if (m_record) {
		m_scripts[ndx].m_fireFrame = m_frame;
		m_scripts[ndx].m_forced = forced;
	}
	runActions(m_scripts[ndx].m_script, 0);
}

Bool CinematicRun::hasPendingTimer()
{
	std::map<AsciiString, Int>::iterator it;
	for (it = m_timers.begin(); it != m_timers.end(); ++it) {
		if (it->second > m_frame) return true;
	}
	return false;
}

Bool CinematicRun::step()
{
	CinematicScope scope;
	Bool firedAny = false;
	Bool anyEligible = false;
	Int firstEligible = -1;
	for (Int i = 0; i < (Int)m_scripts.size(); i++) {
		if (!isEligible(i)) continue;
		anyEligible = true;
		if (firstEligible < 0) firstEligible = i;
		if (checkConditions(m_scripts[i].m_script)) {
			fire(i, false);
			firedAny = true;
		}
	}

	Bool moving = s_camera->updateCameraMovements();
	s_camera->forceRedraw();	// the game does this in W3DView::update after a scripted movement
	if (m_fade.m_fade != ScriptEngine::FADE_NONE) {
		m_fade.updateFades();	// as ScriptEngine::update does every frame
	}
	m_frame++;

	if (firedAny || moving || !s_camera->isCameraMovementFinished() || hasPendingTimer()) {
		return m_frame < MAX_RUN_FRAMES;
	}
	if (!anyEligible) {
		return false;
	}
	// Nothing can happen anymore: the conditions of the next script never become true in WorldBuilder.
	fire(firstEligible, true);
	return m_frame < MAX_RUN_FRAMES;
}

//-------------------------------------------------------------------------------------------------
/// Adds the scripts of a folder and works out why each one runs when it does.
static void analyzeFolder(Script *pFirst, CinematicScriptVec& scripts)
{
	scripts.clear();
	Script *pScript;
	for (pScript = pFirst; pScript; pScript = pScript->getNext()) {
		CinematicScript info;
		info.m_script = pScript;
		for (ScriptAction *pAction = pScript->getAction(); pAction; pAction = pAction->getNext()) {
			if (isCameraAction(pAction->getActionType())) info.m_hasCamera = true;
		}
		scripts.push_back(info);
	}

	std::map<AsciiString, AsciiString> timerSetters, flagSetters;
	size_t i, j;
	for (i = 0; i < scripts.size(); i++) {
		for (ScriptAction *pAction = scripts[i].m_script->getAction(); pAction; pAction = pAction->getNext()) {
			AsciiString name = getParmString(pAction, 0);
			Int type = pAction->getActionType();
			if (type == ScriptAction::SET_TIMER || type == ScriptAction::SET_MILLISECOND_TIMER) {
				timerSetters[name] = scripts[i].m_script->getName();
			} else if (type == ScriptAction::SET_FLAG) {
				flagSetters[name] = scripts[i].m_script->getName();
			} else if (type == ScriptAction::ENABLE_SCRIPT || type == ScriptAction::CALL_SUBROUTINE) {
				for (j = 0; j < scripts.size(); j++) {
					if (j != i && scripts[j].m_script->getName() == name) {
						scripts[j].m_isTarget = true;
						if (scripts[j].m_reason.isNotEmpty()) scripts[j].m_reason.concat("; ");
						scripts[j].m_reason.concat(type == ScriptAction::ENABLE_SCRIPT ? "enabled by " : "called by ");
						scripts[j].m_reason.concat(scripts[i].m_script->getName());
					}
				}
			}
		}
	}

	Bool firstRoot = true;
	for (i = 0; i < scripts.size(); i++) {
		AsciiString reason = scripts[i].m_reason;
		if (!scripts[i].m_isTarget) {
			reason = firstRoot ? "first script of the folder" : "after the script above (guess: folder order)";
			firstRoot = false;
		}
		Bool unknown = false;
		OrCondition *pOr = scripts[i].m_script->getOrCondition();
		for (; pOr; pOr = pOr->getNextOrCondition()) {
			for (Condition *pCond = pOr->getFirstAndCondition(); pCond; pCond = pCond->getNext()) {
				Parameter *p0 = pCond->getParameter(0);
				AsciiString name = p0 ? p0->getString() : AsciiString::TheEmptyString;
				AsciiString part;
				switch (pCond->getConditionType()) {
					case Condition::CONDITION_TRUE:
						break;
					case Condition::CAMERA_MOVEMENT_FINISHED:
						part = "when the camera stops";
						break;
					case Condition::TIMER_EXPIRED:
						part.format("timer %s", name.str());
						if (timerSetters.find(name) != timerSetters.end()) {
							part.concat(" from ");
							part.concat(timerSetters[name]);
						}
						break;
					case Condition::FLAG:
						part.format("flag %s", name.str());
						if (flagSetters.find(name) != flagSetters.end()) {
							part.concat(" from ");
							part.concat(flagSetters[name]);
						}
						break;
					default:
						unknown = true;
						break;
				}
				if (part.isNotEmpty()) {
					reason.concat(", ");
					reason.concat(part);
				}
			}
		}
		if (unknown) {
			reason.concat(", other conditions taken as true");
		}
		scripts[i].m_reason = reason;
	}
}

//-------------------------------------------------------------------------------------------------
// CinematicsDialog

enum { COLUMN_TIME, COLUMN_SCRIPT, COLUMN_CAMERA, COLUMN_WHY };
#define PLAY_TIMER_ID 1

static CinematicsDialog *s_dialog = NULL;	///< the open window

/// Changes when scripts are added, removed or replaced, like when the script editor saves or a map is opened.
static UnsignedInt getScriptsSignature(SidesList& sides)
{
	UnsignedInt sig = sides.getNumSides();
	for (Int side = 0; side < sides.getNumSides(); side++) {
		ScriptList *pList = sides.getSideInfo(side)->getScriptList();
		if (pList == NULL) continue;
		Script *pScript;
		for (pScript = pList->getScript(); pScript; pScript = pScript->getNext()) {
			sig = sig*31 + (UnsignedInt)pScript;
		}
		for (ScriptGroup *pGroup = pList->getScriptGroup(); pGroup; pGroup = pGroup->getNext()) {
			sig = sig*31 + (UnsignedInt)pGroup;
			for (pScript = pGroup->getScript(); pScript; pScript = pScript->getNext()) {
				sig = sig*31 + (UnsignedInt)pScript;
			}
		}
	}
	return sig;
}

void CinematicsDialog::showDialog(CWnd *pParent)
{
	if (s_dialog == NULL) {
		s_dialog = new CinematicsDialog(*TheSidesList, pParent);
		if (!s_dialog->Create(IDD, pParent)) {
			delete s_dialog;
			s_dialog = NULL;
			return;
		}
	}
	s_dialog->ShowWindow(SW_SHOW);
	s_dialog->SetForegroundWindow();
	s_dialog->checkScriptsChanged();
}

Bool CinematicsDialog::checkScriptsChanged()
{
	if (getScriptsSignature(m_sides) == m_signature) {
		return false;
	}
	stopPlayback();
	fillFolders();
	return true;
}

void CinematicsDialog::OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized)
{
	CDialog::OnActivate(nState, pWndOther, bMinimized);
	if (nState != WA_INACTIVE && GetSafeHwnd()) {
		checkScriptsChanged();
	}
}

void CinematicsDialog::PostNcDestroy()
{
	if (s_dialog == this) {
		s_dialog = NULL;
	}
	delete this;
}

CinematicsDialog::CinematicsDialog(SidesList& sides, CWnd* pParent) :
	CDialog(CinematicsDialog::IDD, pParent),
	m_sides(sides),
	m_run(NULL),
	m_endFrame(0),
	m_signature(0)
{
}

CinematicsDialog::~CinematicsDialog()
{
	delete m_run;
}

BEGIN_MESSAGE_MAP(CinematicsDialog, CDialog)
	ON_CBN_SELCHANGE(IDC_CINE_FOLDER, OnFolderChanged)
	ON_BN_CLICKED(IDC_CINE_PLAY, OnPlay)
	ON_BN_CLICKED(IDC_CINE_PLAYSEL, OnPlaySelected)
	ON_BN_CLICKED(IDC_CINE_STOP, OnStop)
	ON_BN_CLICKED(IDC_CINE_INGAME, OnPreviewInGame)
	ON_WM_TIMER()
	ON_WM_ACTIVATE()
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_CINE_LIST, OnItemChanged)
	ON_NOTIFY(NM_DBLCLK, IDC_CINE_LIST, OnDblclkList)
END_MESSAGE_MAP()

BOOL CinematicsDialog::OnInitDialog()
{
	CDialog::OnInitDialog();
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_CINE_LIST);
	list->SetExtendedStyle(LVS_EX_FULLROWSELECT);
	CRect rect;
	list->GetClientRect(&rect);
	Int width = rect.Width() - ::GetSystemMetrics(SM_CXVSCROLL);
	list->InsertColumn(COLUMN_TIME, "Time", LVCFMT_RIGHT, width * 9 / 100);
	list->InsertColumn(COLUMN_SCRIPT, "Script", LVCFMT_LEFT, width * 30 / 100);
	list->InsertColumn(COLUMN_CAMERA, "Camera", LVCFMT_LEFT, width * 9 / 100);
	list->InsertColumn(COLUMN_WHY, "Runs", LVCFMT_LEFT, width * 52 / 100);
	fillFolders();
	return TRUE;
}

/// Lists the folders with camera actions.
void CinematicsDialog::fillFolders()
{
	m_folders.clear();
	m_signature = getScriptsSignature(m_sides);
	CComboBox *combo = (CComboBox*)GetDlgItem(IDC_CINE_FOLDER);
	combo->ResetContent();
	for (Int side = 0; side < m_sides.getNumSides(); side++) {
		ScriptList *pList = m_sides.getSideInfo(side)->getScriptList();
		if (pList == NULL) continue;
		AsciiString player = m_sides.getSideInfo(side)->getDict()->getAsciiString(TheKey_playerName);
		if (player.isEmpty()) player = "(neutral)";

		ScriptGroup *pGroup = NULL;
		Script *pFirst = pList->getScript();
		Bool done = false;
		while (!done) {
			Int numCamera = 0;
			for (Script *pScript = pFirst; pScript; pScript = pScript->getNext()) {
				for (ScriptAction *pAction = pScript->getAction(); pAction; pAction = pAction->getNext()) {
					if (isCameraAction(pAction->getActionType())) numCamera++;
				}
			}
			if (numCamera > 0) {
				CinematicFolder folder;
				folder.m_group = pGroup;
				folder.m_side = side;
				folder.m_numCamera = numCamera;
				folder.m_label.format("%s / %s  (%d camera actions)", player.str(),
					pGroup ? pGroup->getName().str() : "(no folder)", numCamera);
				m_folders.push_back(folder);
				combo->AddString(folder.m_label.str());
			}
			pGroup = pGroup ? pGroup->getNext() : pList->getScriptGroup();
			if (pGroup == NULL) {
				done = true;
			} else {
				pFirst = pGroup->getScript();
			}
		}
	}
	if (!m_folders.empty()) {
		combo->SetCurSel(0);
	}
	loadFolder();
}

static AsciiString formatTime(Int frame)
{
	AsciiString text;
	if (frame < 0) {
		text = "never";
	} else {
		Int tenths = frame * 10 / FRAMES_PER_SECOND;
		text.format("%d:%02d.%d", tenths / 600, (tenths / 10) % 60, tenths % 10);
	}
	return text;
}

/// Reads the selected folder and runs it once to get the times.
void CinematicsDialog::loadFolder()
{
	stopPlayback();
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_CINE_LIST);
	list->DeleteAllItems();
	m_scripts.clear();
	m_endFrame = 0;

	Int sel = ((CComboBox*)GetDlgItem(IDC_CINE_FOLDER))->GetCurSel();
	if (sel < 0 || sel >= (Int)m_folders.size()) {
		GetDlgItem(IDC_CINE_INFO)->SetWindowText("No script folder of this map has camera actions.");
		GetDlgItem(IDC_CINE_DETAILS)->SetWindowText("");
		showTime(0);
		return;
	}
	const CinematicFolder& folder = m_folders[sel];
	ScriptList *pList = m_sides.getSideInfo(folder.m_side)->getScriptList();
	analyzeFolder(folder.m_group ? folder.m_group->getScript() : pList->getScript(), m_scripts);

	CWaitCursor wait;
	CinematicRun run(m_sides, m_scripts, true);
	while (run.step()) {
	}
	m_endFrame = run.getFrame();

	for (Int i = 0; i < (Int)m_scripts.size(); i++) {
		const CinematicScript& info = m_scripts[i];
		Int item = list->InsertItem(i, formatTime(info.m_fireFrame).str());
		list->SetItemText(item, COLUMN_SCRIPT, info.m_script->getName().str());
		list->SetItemText(item, COLUMN_CAMERA, info.m_hasCamera ? "yes" : "");
		AsciiString why = info.m_reason;
		if (info.m_forced) why.concat(" - started anyway, its conditions never became true here");
		list->SetItemText(item, COLUMN_WHY, why.str());
	}

	AsciiString text;
	text.format("Length %s. The order is a guess: scripts that enable or call each other, timers, flags and \"camera movement finished\" are followed, other conditions count as true.",
		formatTime(m_endFrame).str());
	if (run.getMissing().isNotEmpty()) {
		text.concat(" Not found: ");
		text.concat(run.getMissing());
	}
	GetDlgItem(IDC_CINE_INFO)->SetWindowText(text.str());
	showTime(0);
	if (!m_scripts.empty()) {
		list->SetItemState(0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	}
}

Int CinematicsDialog::getSelected()
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_CINE_LIST);
	POSITION pos = list->GetFirstSelectedItemPosition();
	return pos ? list->GetNextSelectedItem(pos) : -1;
}

void CinematicsDialog::showTime(Int frame)
{
	AsciiString text;
	text.format("%s / %s", formatTime(frame).str(), formatTime(m_endFrame).str());
	GetDlgItem(IDC_CINE_TIME)->SetWindowText(text.str());
	GetDlgItem(IDC_CINE_STOP)->EnableWindow(m_run != NULL);
	GetDlgItem(IDC_CINE_PLAY)->EnableWindow(!m_scripts.empty());
	GetDlgItem(IDC_CINE_PLAYSEL)->EnableWindow(!m_scripts.empty());
}

/// Shows the camera of the run in the 3D view.
static void showCamera(CinematicRun *pRun)
{
	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	WbView3d *p3View = pDoc ? pDoc->Get3DView() : NULL;
	if (p3View == NULL || s_camera == NULL) return;
	p3View->setCinematicCamera(s_camera->get3DCamera(), pRun->isLetterboxed(), pRun->getFade().m_fade, pRun->getFade().m_curFadeValue);
	p3View->Invalidate(false);
}

void CinematicsDialog::startPlayback(Int fromScript)
{
	stopPlayback();
	if (m_scripts.empty()) return;
	CWaitCursor wait;
	m_run = new CinematicRun(m_sides, m_scripts, false);
	if (fromScript >= 0 && m_scripts[fromScript].m_fireFrame >= 0) {
		// Runs up to the script without showing it.
		while (!m_run->hasFired(fromScript) && m_run->step()) {
		}
	}
	m_run->setSoundOn(true);	// sounds from here on, not those that were skipped
	showCamera(m_run);
	showTime(m_run->getFrame());
	SetTimer(PLAY_TIMER_ID, TheW3DFrameLengthInMsec, NULL);
}

/// Gives the 3D view its own camera back.
void CinematicsDialog::stopPlayback()
{
	if (GetSafeHwnd()) KillTimer(PLAY_TIMER_ID);
	if (m_run) {
		delete m_run;
		m_run = NULL;
		CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
		WbView3d *p3View = pDoc ? pDoc->Get3DView() : NULL;
		if (p3View) {
			p3View->setCinematicCamera(NULL, false);
			p3View->Invalidate(false);
		}
	}
	if (GetSafeHwnd()) showTime(0);
}

void CinematicsDialog::OnTimer(UINT nIDEvent)
{
	if (nIDEvent != PLAY_TIMER_ID || m_run == NULL) {
		CDialog::OnTimer(nIDEvent);
		return;
	}
	if (checkScriptsChanged()) {
		return;	// the played scripts are gone
	}
	Bool more = m_run->step();
	showCamera(m_run);
	showTime(m_run->getFrame());

	// Selects the script that just ran.
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_CINE_LIST);
	for (Int i = (Int)m_scripts.size()-1; i >= 0; i--) {
		if (m_scripts[i].m_fireFrame == m_run->getFrame()-1) {
			list->SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
			list->EnsureVisible(i, FALSE);
			break;
		}
	}
	if (!more) {
		KillTimer(PLAY_TIMER_ID);	// the last shot stays until Stop
	}
}

void CinematicsDialog::OnFolderChanged()
{
	loadFolder();
}

void CinematicsDialog::OnPlay()
{
	startPlayback(-1);
}

void CinematicsDialog::OnPlaySelected()
{
	startPlayback(getSelected());
}

void CinematicsDialog::OnStop()
{
	stopPlayback();
}

/// Starts the game on this map, so the cinematic runs with the real units, pathing, damage and sound.
/// The game needs -file, which only builds with ENABLE_WORLDBUILDER_PREVIEW (or debug builds) accept.
void CinematicsDialog::OnPreviewInGame()
{
	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	if (pDoc == NULL) return;
	if (pDoc->IsModified() || pDoc->getMapPath().IsEmpty()) {
		if (AfxMessageBox("The game loads the saved map. Save it now?", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
		if (!pDoc->DoFileSave()) return;
	}

	// The game turns Maps\Name.map into Maps\Name\Name.map (ConvertShortMapPathToLongMapPath),
	// so give it the folder above the map folder.
	char path[_MAX_PATH];
	strncpy(path, pDoc->getMapPath(), _MAX_PATH-1);
	path[_MAX_PATH-1] = 0;
	char *fileName = strrchr(path, '\\');
	if (fileName == NULL) return;
	*fileName++ = 0;
	char *folderName = strrchr(path, '\\');
	AsciiString stem = fileName;
	if (stem.endsWithNoCase(".map")) {
		for (Int i = 0; i < 4; i++) stem.removeLastChar();
	}
	if (folderName == NULL || stem.compareNoCase(folderName+1) != 0) {
		AfxMessageBox("The map has to be in a folder with the same name as the map, like Maps\\Name\\Name.map.", MB_OK | MB_ICONINFORMATION);
		return;
	}
	*folderName = 0;
	AsciiString shortPath;
	shortPath.format("%s\\%s", path, fileName);

	// The game is next to WorldBuilder.
	char exe[_MAX_PATH];
	::GetModuleFileName(NULL, exe, _MAX_PATH);
	char *slash = strrchr(exe, '\\');
	if (slash) slash[1] = 0;
	AsciiString exeDir = exe;
	AsciiString exePath = exeDir;
	exePath.concat("generalszh.exe");
	if (::GetFileAttributes(exePath.str()) == 0xFFFFFFFF) {
		AsciiString msg;
		msg.format("generalszh.exe was not found next to WorldBuilder:\n%s", exeDir.str());
		AfxMessageBox(msg.str(), MB_OK | MB_ICONEXCLAMATION);
		return;
	}
	stopPlayback();

	AsciiString args;
	args.format("-win -file \"%s\"", shortPath.str());
	if ((Int)::ShellExecute(GetSafeHwnd(), "open", exePath.str(), args.str(), exeDir.str(), SW_SHOWNORMAL) <= 32) {
		AfxMessageBox("The game could not be started.", MB_OK | MB_ICONEXCLAMATION);
	}
}

void CinematicsDialog::OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	if (getSelected() >= 0) {
		startPlayback(getSelected());
	}
}

void CinematicsDialog::OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	Int sel = getSelected();
	if (sel < 0 || sel >= (Int)m_scripts.size()) {
		GetDlgItem(IDC_CINE_DETAILS)->SetWindowText("");
		return;
	}
	const CinematicScript& info = m_scripts[sel];
	AsciiString text;
	text.format("%s\r\nStarts at %s: %s\r\n\r\nIf\r\n", info.m_script->getName().str(), formatTime(info.m_fireFrame).str(), info.m_reason.str());
	OrCondition *pOr = info.m_script->getOrCondition();
	for (; pOr; pOr = pOr->getNextOrCondition()) {
		for (Condition *pCond = pOr->getFirstAndCondition(); pCond; pCond = pCond->getNext()) {
			text.concat("    ");
			text.concat(pCond->getUiText());
			text.concat("\r\n");
		}
		if (pOr->getNextOrCondition()) text.concat("  OR\r\n");
	}
	text.concat("Then\r\n");
	for (ScriptAction *pAction = info.m_script->getAction(); pAction; pAction = pAction->getNext()) {
		text.concat(isCameraAction(pAction->getActionType()) ? "  * " : "    ");
		text.concat(pAction->getUiText());
		text.concat("\r\n");
	}
	GetDlgItem(IDC_CINE_DETAILS)->SetWindowText(text.str());
}

void CinematicsDialog::OnOK()
{
	stopPlayback();
	DestroyWindow();
}

void CinematicsDialog::OnCancel()
{
	stopPlayback();
	DestroyWindow();
}
