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

// CoopScripts.h
// Helps with porting a mission map to a coop map. The sides "CoopPlayer1", "CoopPlayer2", ... are the
// ones the lobby players take over, but the scripts of a mission only know its one original player.
// Finds the scripts that refer to CoopPlayer1 and can edit them to include the other coop players.
// Only uses script conditions and actions of the retail game.

#pragma once

#include "GameLogic/SidesList.h"
#include <vector>

class Script;

/// One thing to look at in one script.
struct CoopFinding
{
	enum Kind
	{
		CONDITIONS,		///< conditions that only test CoopPlayer1. can be winged.
		COPY_ACTIONS,	///< actions that every coop player should get too. can be winged.
		FREE_STUFF,		///< units or teams given to a coop player. the map maker has to choose who gets them.
		CHECK_SELF,		///< can't be edited automatically.
		OWN_SCRIPTS,	///< the map maker made a separate script for each coop player.
		LOCAL_PLAYERS	///< uses <Local Player>, which is a different player on each PC. can be winged.
	};

	Kind				m_kind;
	Bool				m_done;					///< already covers all coop players
	Bool				m_checked;			///< the map maker has marked it as checked by hand
	Script *		m_script;
	AsciiString m_location;			///< player and folder of the script
	AsciiString m_subject;			///< FREE_STUFF: the team or unit that is given away. OWN_SCRIPTS: the players without a script.
	Int					m_receiver;			///< FREE_STUFF: 1-based coop player that gets it. LOCAL_PLAYERS: the player to use instead, 0 for all.
	Bool				m_canCopyTeam;	///< FREE_STUFF only: every coop player can get an own copy
	AsciiString m_details;			///< multi line description

	CoopFinding() : m_kind(CHECK_SELF), m_done(false), m_checked(false), m_script(NULL), m_receiver(0), m_canCopyTeam(false) {}
	Bool canWing() const { return !m_done && !m_checked && (m_kind == CONDITIONS || m_kind == COPY_ACTIONS || m_kind == LOCAL_PLAYERS); }
};
typedef std::vector<CoopFinding> CoopFindingVec;

/// What removing coop players does (or would do).
struct CoopRemoval
{
	Int m_players;
	Int m_ownScripts;				///< scripts in the lists of the removed players, which go with them
	Int m_emptySlotScripts;
	Int m_conditions;
	Int m_actions;
	Int m_returnedTeams;		///< teams of the mission that CoopPlayer1 gets back
	Int m_objects;					///< objects on the map that lose their team
	std::vector<AsciiString> m_leftovers;	///< scripts that still mention a removed player

	CoopRemoval() : m_players(0), m_ownScripts(0), m_emptySlotScripts(0), m_conditions(0), m_actions(0),
		m_returnedTeams(0), m_objects(0) {}
	Bool isEmpty() const { return m_players + m_emptySlotScripts + m_conditions + m_actions == 0; }
};

namespace CoopScripts
{
	enum { MAX_COOP_PLAYERS = 8 };

	AsciiString playerName(Int coopIndex);	///< 1-based

	/// Number of consecutive sides CoopPlayer1..N.
	Int countPlayers(SidesList& sides);

	/// Adds the missing sides up to CoopPlayer<count> as copies of CoopPlayer1, and makes all players
	/// regard every coop player like CoopPlayer1. Also adds the scripts for empty slots.
	/// Returns false and fills the error if not possible.
	Bool setUpPlayers(SidesList& sides, Int count, AsciiString& error);

	/// The reverse of setUpPlayers and wingIt: removes the coop players above <count>, their teams, their
	/// empty slot scripts, and the conditions and actions that repeat the ones of CoopPlayer1 for them. Also
	/// cleans up after players that were removed in the Player List. Everything else that mentions them is
	/// kept and listed as a leftover.
	void removePlayers(SidesList& sides, Int count, CoopRemoval& removal);

	/// Adds the missing alliances of the coop players. Returns how many are (or would be) added.
	Int fixAlliances(SidesList& sides, Bool apply);

	/// Adds the missing scripts that hand everything of a coop player to CoopPlayer1 at the start of the
	/// game if nobody plays that slot. Returns how many are (or would be) added.
	/// The game tells them about an empty slot with start position 0, see CoopCampaign in the game code.
	Int addEmptySlotScripts(SidesList& sides, Bool apply);

	/// Does a coop player have anything to play with? That is a building or unit on the map, or a team that
	/// has units in it. Returns the players that have nothing, like "CoopPlayer2, CoopPlayer3".
	AsciiString findPlayersWithoutUnits(SidesList& sides);

	void findScripts(SidesList& sides, CoopFindingVec& findings);

	/// Marks a finding as checked by hand, or removes the mark. The mark is a line in the comment of the
	/// script, so it is saved with the map.
	void setChecked(SidesList& sides, const CoopFinding& finding, Bool checked);

	/// Edit the script of a CONDITIONS, COPY_ACTIONS or LOCAL_PLAYERS finding to include all coop players.
	void wingIt(SidesList& sides, const CoopFinding& finding);

	/// FREE_STUFF: let another coop player have it.
	void giveTo(SidesList& sides, const CoopFinding& finding, Int coopIndex);

	/// FREE_STUFF: give each other coop player an own copy of the reinforcement team.
	void copyTeamForEach(SidesList& sides, const CoopFinding& finding);

	/// The difficulty teams of a player: team<Player>_Normal is there on Normal and Hard, team<Player>_Hard
	/// only on Hard, and the default team of the player on every difficulty. Adds the missing teams, and the
	/// scripts that delete them at the start on the difficulties without them. Those are normal scripts in the
	/// folder "Coop Difficulty" of the player, so they can be edited. Returns how many teams and scripts are
	/// (or would be) added, or -1 and fills the error if not possible.
	Int addDifficultyTeams(SidesList& sides, const AsciiString& player, Bool apply, AsciiString& error);
}

/////////////////////////////////////////////////////////////////////////////
// CoopBasePlayerDialog dialog. Asks which player of the mission becomes CoopPlayer1, or which enemy player
// gets difficulty teams.

class CoopBasePlayerDialog : public CDialog
{
public:
	CoopBasePlayerDialog(SidesList& sides, Bool forEnemy, CWnd* pParent = NULL);

	enum { IDD = IDD_COOP_BASE_PLAYER };

	AsciiString getPlayer() const { return m_player; }

protected:
	SidesList&	m_sides;
	Bool				m_forEnemy;
	AsciiString	m_player;

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};

/////////////////////////////////////////////////////////////////////////////
// CoopScriptsDialog dialog. Works directly on the given sides, which are the working copy of the
// script dialog, so cancelling the script dialog discards everything.

class CoopScriptsDialog : public CDialog
{
public:
	CoopScriptsDialog(SidesList& sides, CWnd* pParent = NULL);
	~CoopScriptsDialog();

	enum { IDD = IDD_COOP_SCRIPTS };

	Bool isChanged() const { return m_changed; }

protected:
	SidesList&			m_sides;
	SidesList *			m_undo;				///< state before the last edit
	CoopFindingVec	m_findings;
	Bool						m_changed;
	Bool						m_filling;

	void refresh(Bool keepTicks);
	void updateButtons();
	void setUndo(SidesList *before);
	Int getSelected();							///< index into m_findings, or -1
	void setAllTicks(Bool tick);
	Bool removeExtraPlayers(Int wanted);	///< asks first. Returns false if there is nothing to remove.
	Bool chooseBasePlayer();				///< makes a player of the mission CoopPlayer1. Returns false if cancelled.
	Bool areSelectedChecked();			///< is everything that is selected and still open marked as checked?

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnSetUpSlots();
	afx_msg void OnTickAll();
	afx_msg void OnTickNone();
	afx_msg void OnWingIt();
	afx_msg void OnUndoWing();
	afx_msg void OnEditScript();
	afx_msg void OnGiveApply();
	afx_msg void OnHideDone();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnMarkChecked();
	afx_msg void OnCheckedList();
	afx_msg void OnMapSettings();
	afx_msg void OnCampaign();
	afx_msg void OnDifficultyTeams();
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnItemChanging(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};
