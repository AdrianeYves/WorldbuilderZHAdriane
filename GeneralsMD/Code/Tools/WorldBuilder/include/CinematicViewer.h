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

// CinematicViewer.h
// Plays the camera movements of a script folder in the 3D view. The camera itself is the camera of the
// game (W3DView), driven the same way the script engine drives it, so the result matches the game.
// Which script runs when is guessed: the scripts of a folder are assumed to belong together.

#pragma once

#ifndef CINEMATIC_VIEWER_H
#define CINEMATIC_VIEWER_H

#include "GameLogic/SidesList.h"
#include <vector>

class Script;
class ScriptGroup;
class CinematicRun;

/// One script of the played folder.
struct CinematicScript
{
	Script *		m_script;
	AsciiString	m_reason;				///< why it is played at that point
	Bool				m_hasCamera;		///< has camera actions
	Bool				m_isTarget;			///< enabled or called by another script of the folder
	Int					m_fireFrame;		///< frame it ran in the last full run, -1 if never
	Bool				m_forced;				///< ran although its conditions never became true
	CinematicScript() : m_script(NULL), m_hasCamera(false), m_isTarget(false), m_fireFrame(-1), m_forced(false) {}
};
typedef std::vector<CinematicScript> CinematicScriptVec;

/// A folder (or the scripts without a folder) of one player.
struct CinematicFolder
{
	AsciiString		m_label;			///< "Player / Folder"
	ScriptGroup *	m_group;			///< NULL for the scripts without a folder
	Int						m_side;
	Int						m_numCamera;	///< camera actions in it
};
typedef std::vector<CinematicFolder> CinematicFolderVec;

/////////////////////////////////////////////////////////////////////////////
// CinematicsDialog dialog, a separate window opened from the toolbar. Only reads the scripts.
class CinematicsDialog : public CDialog
{
public:
	CinematicsDialog(SidesList& sides, CWnd* pParent = NULL);
	~CinematicsDialog();

	enum { IDD = IDD_CINEMATICS };

	static void showDialog(CWnd *pParent);		///< opens the window, or brings it up again

protected:
	SidesList&					m_sides;
	CinematicFolderVec	m_folders;
	CinematicScriptVec	m_scripts;
	CinematicRun *			m_run;				///< the playback, NULL if stopped
	Int									m_endFrame;		///< length of the full run
	UnsignedInt					m_signature;	///< of the scripts it read, to see when they changed

	void fillFolders();
	void loadFolder();
	void startPlayback(Int fromScript);	///< -1 plays from the start
	void stopPlayback();
	void showTime(Int frame);
	Int getSelected();
	Bool checkScriptsChanged();	///< reloads if the scripts were edited or another map was opened

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	virtual void OnCancel();
	virtual void PostNcDestroy();
	afx_msg void OnActivate(UINT nState, CWnd* pWndOther, BOOL bMinimized);
	afx_msg void OnFolderChanged();
	afx_msg void OnPlay();
	afx_msg void OnPlaySelected();
	afx_msg void OnStop();
	afx_msg void OnPreviewInGame();
	afx_msg void OnTimer(UINT nIDEvent);
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};

#endif // CINEMATIC_VIEWER_H
