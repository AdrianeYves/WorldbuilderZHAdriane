// CoopFiles.h
// Edits the settings files of coop maps: the coopmap.ini next to a map, and the campaigncoop.ini one folder
// above it. The game reads them in CoopCampaignFile.cpp and CampaignManager.cpp, so the names and defaults
// here have to match those.

#pragma once

#include <vector>

typedef std::vector<CString> CStringVec;

/// A block of an ini file, from its first line to the line with its End.
struct CoopIniBlock
{
	Int			m_start;
	Int			m_end;
	CString	m_type;
	CString	m_name;

	CoopIniBlock() : m_start(0), m_end(0) {}
};
typedef std::vector<CoopIniBlock> CoopIniBlockVec;

/// An ini file as a list of lines. Only the lines that are edited change, so all comments are kept.
/// Adding or removing lines moves the blocks behind them, so look blocks up again after an edit.
class CoopIniFile
{
public:
	CoopIniFile() : m_changed(false), m_unixLines(false) {}

	Bool load(const CString& path);		///< A missing file is fine and has no lines. Returns false if it can't be read.
	Bool save();
	Bool isChanged() const { return m_changed; }
	Bool isEmpty() const { return m_lines.empty(); }
	const CString& getPath() const { return m_path; }

	Int findMissingEnd() const;				///< Line of the first block without an End, or -1
	void getBlocks(const char *type, CoopIniBlockVec& blocks) const;
	void getMissions(const CoopIniBlock& campaign, CoopIniBlockVec& missions) const;
	Bool findBlock(const char *type, const CString& name, CoopIniBlock& block) const;
	Bool findMission(const CString& campaign, const CString& name, CoopIniBlock& block) const;

	CString getField(const CoopIniBlock& block, const char *key) const;		///< Empty if it is not set
	/// An empty value removes the field, or turns it into a comment.
	void setField(const CoopIniBlock& block, const char *key, const CString& value, Bool keepAsComment);
	void setBlockName(const CoopIniBlock& block, const CString& name);
	void removeBlock(const CoopIniBlock& block);
	void insertLines(Int line, const CStringVec& lines);
	void append(const CStringVec& lines);

	/// Lines that the game ignores or can't read, with a description of each.
	void findProblems(std::vector<Int>& lines, CString& description) const;
	void commentOut(Int line);

private:
	Int findEnd(Int start) const;

	CString			m_path;
	CStringVec	m_lines;
	Bool				m_changed;
	Bool				m_unixLines;
};

/////////////////////////////////////////////////////////////////////////////
// CoopSettingsDialog dialog. The settings that a campaign and a single map have in common.
// An empty value means that the setting is not in the file.

class CoopSettingsDialog : public CDialog
{
public:
	CoopSettingsDialog(const CString& title, const CString& info, const CStringVec& values,
		const CStringVec& inherited, const CStringVec& inheritedFrom, CWnd* pParent = NULL);

	enum { IDD = IDD_COOP_SETTINGS };

	const CStringVec& getValues() const { return m_values; }

protected:
	CString			m_title;
	CString			m_info;
	CStringVec	m_values;
	CStringVec	m_inherited;			///< what counts if the setting is not in the file
	CStringVec	m_inheritedFrom;
	Bool				m_filling;

	Int getSelected();
	void showRow(Int row);
	void showSelected();

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnSelchangeValue();
	afx_msg void OnChangeValue();
	DECLARE_MESSAGE_MAP()
};

/////////////////////////////////////////////////////////////////////////////
// CoopCampaignDialog dialog. The missions of a campaigncoop.ini in the order they are played.

class CoopCampaignDialog : public CDialog
{
public:
	CoopCampaignDialog(CoopIniFile& file, const CString& currentMap, CWnd* pParent = NULL);

	enum { IDD = IDD_COOP_CAMPAIGN };
	enum { NUM_FIELDS = 14 };

	struct Mission
	{
		CString	m_name;
		CString	m_map;									///< relative to the folder of the campaign
		CString	m_fields[NUM_FIELDS];
	};

protected:
	CoopIniFile&					m_file;
	CString								m_folder;
	CString								m_currentMap;
	CString								m_campaign;			///< name in the file, empty if there is no campaign yet
	std::vector<Mission>	m_missions;
	CStringVec						m_removed;
	CStringVec						m_settings;
	CStringVec						m_oldSettings;
	Bool									m_filling;

	void loadCampaign();
	Bool saveCampaign();
	void fillList(Int select);
	void fillMaps();
	void showMission();
	Int getSelected();
	void move(Int offset);
	CString getDefinedFile(const char *type, const CString& name) const;
	void defineFile(const char *type, const CString& name, const CString& fileName);

	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnSettings();
	afx_msg void OnMoveUp();
	afx_msg void OnMoveDown();
	afx_msg void OnRemove();
	afx_msg void OnAdd();
	afx_msg void OnChangeField(UINT id);
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};

namespace CoopFiles
{
	void editMapSettings(CWnd *parent);		///< coopmap.ini of the open map
	void editCampaign(CWnd *parent);			///< campaigncoop.ini of the open map
}
