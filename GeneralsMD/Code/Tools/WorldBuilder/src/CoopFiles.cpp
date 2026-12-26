// CoopFiles.cpp

#include "StdAfx.h"
#include "WorldBuilder.h"
#include "WorldBuilderDoc.h"
#include "CoopFiles.h"

static const char *const CAMPAIGN_FILE_NAME = "campaigncoop.ini";
static const char *const MAP_FILE_NAME = "coopmap.ini";

//-------------------------------------------------------------------------------------------------
// Settings
//-------------------------------------------------------------------------------------------------

enum SettingType { SETTING_BOOL, SETTING_PERCENT, SETTING_HOST_LEAVE, SETTING_AI };

enum { MAX_PERCENT = 500 };		// CoopOptions::MAX_PERCENT

struct CoopSetting
{
	const char *	m_key;
	SettingType		m_type;
	const char *	m_default;		///< what the game uses if no file sets it
	const char *	m_title;
	const char *	m_help;
};

#define REMOVE_IF_EMPTY_HELP "Yes: if nobody plays this slot, the units and buildings that the map places for it are not there. " \
	"No: nothing is removed and the map scripts decide, like the empty slot scripts of Set Up Slots."

#define ALLOW_AI_HELP "No: the lobby offers no computer players for this slot. Skirmish: the host can select one and it gets the skirmish AI. " \
	"Map: the scripts of the map play it. Any player gets a starting base at the waypoint Coop_Player_N."

// To support another setting of the game, add it here.
static const CoopSetting s_settings[] =
{
	{ "DisableMoneySelector", SETTING_BOOL, "No", "Hide starting cash in the lobby",
		"Yes: the lobby offers no starting cash. Use it for maps that hand out the money with their scripts." },
	{ "ShareMoney", SETTING_BOOL, "No", "Share money",
		"Yes: all human players spend from one pool, which starts with the money of everybody together. Computer players keep their own money." },
	{ "ShareTechBonuses", SETTING_BOOL, "Yes", "Share tech building bonuses",
		"Yes: all human players get the bonuses of the tech buildings that one of them owns, like the oil refinery, hospital and repair bay." },
	{ "OnHostLeave", SETTING_HOST_LEAVE, "Defeat", "If the host leaves",
		"Defeat: everybody loses the mission. Continue: the others play on, which the map scripts must handle. If any other player leaves, the host gets everything they have." },
	{ "ScaleEnemies", SETTING_BOOL, "No", "Stronger enemies with more players",
		"Yes: the enemies get the percentages below for each player after the first. No: all of them are off." },
	{ "EnemyUnitsPerExtraPlayer", SETTING_PERCENT, "50", "   Enemy units (%)",
		"More units in every enemy team, in percent for each player after the first (0 to 500). Needs stronger enemies to be on." },
	{ "EnemyMoneyPerExtraPlayer", SETTING_PERCENT, "50", "   Enemy starting cash (%)",
		"More starting cash for the enemies, in percent for each player after the first (0 to 500). Needs stronger enemies to be on." },
	{ "EnemyBuildSpeedPerExtraPlayer", SETTING_PERCENT, "25", "   Enemy build speed (%)",
		"Faster production and construction for the enemies, in percent for each player after the first (0 to 500). Needs stronger enemies to be on." },
	{ "EnemyBuildingHealthPerExtraPlayer", SETTING_PERCENT, "0", "   Enemy building health (%)",
		"More max health for enemy buildings, in percent for each player after the first (0 to 500). Needs stronger enemies to be on." },
	{ "RemoveCoopPlayer2IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer2 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer3IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer3 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer4IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer4 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer5IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer5 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer6IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer6 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer7IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer7 if empty", REMOVE_IF_EMPTY_HELP },
	{ "RemoveCoopPlayer8IfEmpty", SETTING_BOOL, "No", "Remove CoopPlayer8 if empty", REMOVE_IF_EMPTY_HELP },
	{ "AllowCoopPlayer2AI", SETTING_AI, "No", "Allow AI for CoopPlayer2", ALLOW_AI_HELP },
	{ "AllowCoopPlayer3AI", SETTING_AI, "No", "Allow AI for CoopPlayer3", ALLOW_AI_HELP },
	{ "AllowCoopPlayer4AI", SETTING_AI, "No", "Allow AI for CoopPlayer4", ALLOW_AI_HELP },
	{ "AllowCoopPlayer5AI", SETTING_AI, "No", "Allow AI for CoopPlayer5", ALLOW_AI_HELP },
	{ "AllowCoopPlayer6AI", SETTING_AI, "No", "Allow AI for CoopPlayer6", ALLOW_AI_HELP },
	{ "AllowCoopPlayer7AI", SETTING_AI, "No", "Allow AI for CoopPlayer7", ALLOW_AI_HELP },
	{ "AllowCoopPlayer8AI", SETTING_AI, "No", "Allow AI for CoopPlayer8", ALLOW_AI_HELP },
	{ "DebugMode", SETTING_BOOL, "No", "Debug panel with cheats",
		"Yes: the players get a panel with cheats and a list of the enemy teams. Set it to No before you release the map." },
};
enum { NUM_SETTINGS = sizeof(s_settings) / sizeof(s_settings[0]) };

// The values of everything that is not a number.
static Int getNumChoices(const CoopSetting& setting)
{
	return setting.m_type == SETTING_AI ? 3 : 2;
}

static const char *getChoice(const CoopSetting& setting, Int index)
{
	if (setting.m_type == SETTING_AI)
		return index == 0 ? "No" : (index == 1 ? "Skirmish" : "Map");
	if (setting.m_type == SETTING_HOST_LEAVE)
		return index == 0 ? "Defeat" : "Continue";
	return index == 0 ? "Yes" : "No";
}

// Returns the value the way it is shown here, or nothing if the game can't read it.
static CString cleanValue(const CoopSetting& setting, const CString& value)
{
	if (setting.m_type == SETTING_PERCENT)
	{
		Int number = 0;
		if (sscanf(value, "%d", &number) != 1)
			return "";
		CString text;
		text.Format("%d", number < 0 ? 0 : (number > MAX_PERCENT ? MAX_PERCENT : number));
		return text;
	}
	for (Int i = 0; i < getNumChoices(setting); i++)
	{
		if (value.CompareNoCase(getChoice(setting, i)) == 0)
			return getChoice(setting, i);
	}
	if (setting.m_type == SETTING_AI)
	{
		if (value.CompareNoCase("yes") == 0 || value.CompareNoCase("true") == 0)
			return "Skirmish";
		if (value.CompareNoCase("false") == 0)
			return "No";
	}
	// The game also takes these, but only here.
	if (strncmp(setting.m_key, "RemoveCoopPlayer", 16) == 0)
	{
		if (value.CompareNoCase("true") == 0)
			return "Yes";
		if (value.CompareNoCase("false") == 0)
			return "No";
	}
	return "";
}

//-------------------------------------------------------------------------------------------------
// Ini files
//-------------------------------------------------------------------------------------------------

static const char *const s_missionKeys[] = { "Map", "NextMission", "IntroMovie", "ObjectiveLine0", "ObjectiveLine1",
	"ObjectiveLine2", "ObjectiveLine3", "ObjectiveLine4", "BriefingVoice", "UnitNames0", "UnitNames1", "UnitNames2",
	"GeneralName", "LocationNameLabel", "VoiceLength", NULL };

static const char *const s_campaignKeys[] = { "FirstMission", "CampaignNameLabel", "FinalVictoryMovie",
	"IsChallengeCampaign", "PlayerFaction", NULL };

static Bool isKey(const char *const *keys, const CString& key)
{
	for (; *keys; keys++)
	{
		if (key == *keys)
			return true;
	}
	return false;
}

static Bool isSeparator(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '=';
}

// Splits a line like the game does. The key is empty if the line has nothing but a comment.
static void parseLine(const CString& line, CString& key, CString& value)
{
	CString text = line;
	const Int comment = text.Find(';');
	if (comment >= 0)
		text = text.Left(comment);

	const Int length = text.GetLength();
	Int start = 0;
	while (start < length && isSeparator(text[start]))
		start++;
	Int end = start;
	while (end < length && !isSeparator(text[end]))
		end++;
	key = text.Mid(start, end - start);
	while (end < length && isSeparator(text[end]))
		end++;
	value = text.Mid(end);
	value.TrimRight();
	const Int last = value.GetLength() - 1;
	if (last > 0 && value[0] == '"' && value[last] == '"')
		value = value.Mid(1, last - 1);
}

static CString getIndent(const CString& line)
{
	Int end = 0;
	while (end < line.GetLength() && (line[end] == ' ' || line[end] == '\t'))
		end++;
	return line.Left(end);
}

// Is it a setting that is turned off with a semicolon, like "; ShareMoney = Yes"?
static Bool isCommentedField(const CString& line, const char *key)
{
	CString text = line;
	text.TrimLeft();
	if (text.IsEmpty() || text[0] != ';')
		return false;
	text.TrimLeft("; \t");
	CString foundKey, value;
	parseLine(text, foundKey, value);
	return foundKey.CompareNoCase(key) == 0 && text.Find('=') >= 0 && !value.IsEmpty() && value.FindOneOf(" \t") < 0;
}

Bool CoopIniFile::load(const CString& path)
{
	m_path = path;
	m_lines.clear();
	m_changed = false;
	m_unixLines = false;

	if (::GetFileAttributes(path) == 0xFFFFFFFF)
		return true;
	FILE *file = fopen(path, "rb");
	if (file == NULL)
		return false;

	CString line;
	Bool hasReturn = false;
	Int c;
	while ((c = fgetc(file)) != EOF)
	{
		if (c == '\n')
		{
			m_lines.push_back(line);
			line.Empty();
		}
		else if (c == '\r')
			hasReturn = true;
		else
			line += (char)c;
	}
	if (!line.IsEmpty())
		m_lines.push_back(line);
	const Bool ok = !ferror(file);
	fclose(file);
	m_unixLines = !m_lines.empty() && !hasReturn;
	return ok;
}

Bool CoopIniFile::save()
{
	// Written next to it first, so that the old file survives if this fails.
	const CString tempPath = m_path + ".tmp";
	FILE *file = fopen(tempPath, "wb");
	if (file == NULL)
		return false;
	for (size_t i = 0; i < m_lines.size(); i++)
	{
		fputs(m_lines[i], file);
		fputs(m_unixLines ? "\n" : "\r\n", file);
	}
	Bool ok = !ferror(file);
	if (fclose(file) != 0)
		ok = false;
	if (ok)
		ok = ::CopyFile(tempPath, m_path, FALSE) != 0;
	::DeleteFile(tempPath);
	if (ok)
		m_changed = false;
	return ok;
}

// Returns the number of lines if there is no End.
Int CoopIniFile::findEnd(Int start) const
{
	CString key, value;
	parseLine(m_lines[start], key, value);
	const Bool isCampaign = key == "Campaign";
	Int depth = 1;
	const Int count = m_lines.size();
	for (Int line = start + 1; line < count; line++)
	{
		parseLine(m_lines[line], key, value);
		if (key.CompareNoCase("End") == 0)
		{
			if (--depth == 0)
				return line;
		}
		else if (isCampaign && key == "Mission")
			depth++;
	}
	return count;
}

Int CoopIniFile::findMissingEnd() const
{
	CString key, value;
	const Int count = m_lines.size();
	for (Int line = 0; line < count; line++)
	{
		parseLine(m_lines[line], key, value);
		if (key.IsEmpty())
			continue;
		const Int end = findEnd(line);
		if (end >= count)
			return line;
		line = end;
	}
	return -1;
}

void CoopIniFile::getBlocks(const char *type, CoopIniBlockVec& blocks) const
{
	blocks.clear();
	const Int count = m_lines.size();
	for (Int line = 0; line < count; line++)
	{
		CoopIniBlock block;
		parseLine(m_lines[line], block.m_type, block.m_name);
		if (block.m_type.IsEmpty())
			continue;
		block.m_start = line;
		block.m_end = findEnd(line);
		if (block.m_type == type && block.m_end < count)
			blocks.push_back(block);
		line = block.m_end;
	}
}

void CoopIniFile::getMissions(const CoopIniBlock& campaign, CoopIniBlockVec& missions) const
{
	missions.clear();
	for (Int line = campaign.m_start + 1; line < campaign.m_end; line++)
	{
		CoopIniBlock block;
		parseLine(m_lines[line], block.m_type, block.m_name);
		if (block.m_type != "Mission")
			continue;
		block.m_start = line;
		block.m_end = findEnd(line);
		missions.push_back(block);
		line = block.m_end;
	}
}

// If there are more with this name, the game uses the last one.
Bool CoopIniFile::findBlock(const char *type, const CString& name, CoopIniBlock& block) const
{
	CoopIniBlockVec blocks;
	getBlocks(type, blocks);
	for (Int i = (Int)blocks.size() - 1; i >= 0; i--)
	{
		if (blocks[i].m_name.CompareNoCase(name) == 0)
		{
			block = blocks[i];
			return true;
		}
	}
	return false;
}

Bool CoopIniFile::findMission(const CString& campaign, const CString& name, CoopIniBlock& block) const
{
	CoopIniBlock parent;
	if (!findBlock("Campaign", campaign, parent))
		return false;
	CoopIniBlockVec missions;
	getMissions(parent, missions);
	for (Int i = (Int)missions.size() - 1; i >= 0; i--)
	{
		if (missions[i].m_name.CompareNoCase(name) == 0)
		{
			block = missions[i];
			return true;
		}
	}
	return false;
}

CString CoopIniFile::getField(const CoopIniBlock& block, const char *wanted) const
{
	CString result, key, value;
	for (Int line = block.m_start + 1; line < block.m_end; line++)
	{
		parseLine(m_lines[line], key, value);
		if (block.m_type == "Campaign" && key == "Mission")
			line = findEnd(line);
		else if (key == wanted)
			result = value;
	}
	return result;
}

void CoopIniFile::setField(const CoopIniBlock& block, const char *wanted, const CString& newValue, Bool keepAsComment)
{
	std::vector<Int> found;
	Int lastField = block.m_start;
	Int commented = -1;
	CString key, value;
	for (Int line = block.m_start + 1; line < block.m_end; line++)
	{
		parseLine(m_lines[line], key, value);
		if (block.m_type == "Campaign" && key == "Mission")
			line = findEnd(line);
		else if (!key.IsEmpty())
		{
			lastField = line;
			if (key.CompareNoCase(wanted) == 0)
				found.push_back(line);
		}
		else if (isCommentedField(m_lines[line], wanted))
			commented = line;
	}

	if (newValue.IsEmpty())
	{
		for (Int i = (Int)found.size() - 1; i >= 0; i--)
		{
			if (keepAsComment)
				commentOut(found[i]);
			else
				m_lines.erase(m_lines.begin() + found[i]);
			m_changed = true;
		}
		return;
	}

	m_changed = true;
	if (!found.empty())
	{
		const CString old = m_lines[found.back()];
		const Int comment = old.Find(';');
		const CString field = comment >= 0 ? old.Left(comment) : old;
		CString text = getIndent(old) + wanted + (field.Find('=') >= 0 ? " = " : " ") + newValue;
		if (comment >= 0)
			text += "  " + old.Mid(comment);
		m_lines[found.back()] = text;
	}
	else if (commented >= 0)
	{
		const CString text = getIndent(m_lines[commented]) + wanted + " = " + newValue;
		m_lines[commented] = text;
	}
	else
	{
		CString added = getIndent(m_lines[lastField]);
		if (lastField == block.m_start)
			added += "  ";
		added += wanted;
		added += " = " + newValue;
		m_lines.insert(m_lines.begin() + lastField + 1, added);
	}
}

void CoopIniFile::setBlockName(const CoopIniBlock& block, const CString& name)
{
	const CString old = m_lines[block.m_start];
	const Int comment = old.Find(';');
	CString text = getIndent(old) + block.m_type + " " + name;
	if (comment >= 0)
		text += "  " + old.Mid(comment);
	m_lines[block.m_start] = text;
	m_changed = true;
}

void CoopIniFile::removeBlock(const CoopIniBlock& block)
{
	Int start = block.m_start;
	CString before = start > 0 ? m_lines[start - 1] : CString("-");
	before.TrimLeft();
	if (before.IsEmpty())
		start--;
	m_lines.erase(m_lines.begin() + start, m_lines.begin() + block.m_end + 1);
	m_changed = true;
}

void CoopIniFile::insertLines(Int line, const CStringVec& lines)
{
	m_lines.insert(m_lines.begin() + line, lines.begin(), lines.end());
	m_changed = true;
}

void CoopIniFile::append(const CStringVec& lines)
{
	insertLines(m_lines.size(), lines);
}

void CoopIniFile::commentOut(Int line)
{
	const CString indent = getIndent(m_lines[line]);
	const CString text = indent + "; " + m_lines[line].Mid(indent.GetLength());
	m_lines[line] = text;
	m_changed = true;
}

void CoopIniFile::findProblems(std::vector<Int>& lines, CString& description) const
{
	CoopIniBlockVec blocks, campaigns;
	getBlocks("CoopMap", blocks);
	getBlocks("Campaign", campaigns);
	blocks.insert(blocks.end(), campaigns.begin(), campaigns.end());

	for (size_t b = 0; b < blocks.size(); b++)
	{
		const Bool isCampaign = blocks[b].m_type == "Campaign";
		Bool inMission = false;
		for (Int line = blocks[b].m_start + 1; line < blocks[b].m_end; line++)
		{
			CString key, value, problem;
			parseLine(m_lines[line], key, value);
			if (key.IsEmpty())
				continue;
			if (isCampaign && key == "Mission")
			{
				inMission = true;
				continue;
			}
			if (key.CompareNoCase("End") == 0)
			{
				inMission = false;
				continue;
			}

			Bool known = isCampaign && isKey(inMission ? s_missionKeys : s_campaignKeys, key);
			for (Int i = 0; i < NUM_SETTINGS && !known && !inMission; i++)
			{
				if (key != s_settings[i].m_key)
					continue;
				known = true;
				if (cleanValue(s_settings[i], value).IsEmpty())
					problem.Format("Line %d: %s can't be '%s'\n", line + 1, (LPCTSTR)key, (LPCTSTR)value);
			}
			if (!known)
				problem.Format("Line %d: unknown name %s\n", line + 1, (LPCTSTR)key);
			if (!problem.IsEmpty())
			{
				lines.push_back(line);
				description += problem;
			}
		}
	}
}

static void readSettings(const CoopIniFile& file, const CoopIniBlock& block, CStringVec& values)
{
	for (Int i = 0; i < NUM_SETTINGS; i++)
		values[i] = cleanValue(s_settings[i], file.getField(block, s_settings[i].m_key));
}

//-------------------------------------------------------------------------------------------------
// Opening and saving
//-------------------------------------------------------------------------------------------------

static Bool openFile(CoopIniFile& file, const CString& path, CWnd *parent)
{
	if (!file.load(path))
	{
		parent->MessageBox("Can't read this file:\n\n" + path, "Coop Files", MB_OK | MB_ICONWARNING);
		return false;
	}
	CString text;
	const Int missingEnd = file.findMissingEnd();
	if (missingEnd >= 0)
	{
		text.Format("The block that begins in line %d has no End, so neither the game nor WorldBuilder can read this file. "
			"Please fix it in a text editor first:\n\n%s", missingEnd + 1, (LPCTSTR)path);
		parent->MessageBox(text, "Coop Files", MB_OK | MB_ICONWARNING);
		return false;
	}

	std::vector<Int> lines;
	CString problems;
	file.findProblems(lines, problems);
	if (!lines.empty())
	{
		text = "WorldBuilder doesn't know these lines. The name or the value is probably wrong:\n\n" + problems +
			"\nTurn them into comments? This is saved when you press OK in the next window.\n\n" + path;
		if (parent->MessageBox(text, "Coop Files", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES)
		{
			for (size_t i = 0; i < lines.size(); i++)
				file.commentOut(lines[i]);
		}
	}
	return true;
}

static void saveFile(CoopIniFile& file, CWnd *parent)
{
	if (file.isChanged() && !file.save())
		parent->MessageBox("Can't write this file, it was not changed:\n\n" + file.getPath(), "Coop Files", MB_OK | MB_ICONWARNING);
}

// Maps\Campaign\Name\Name.map has the map folder Maps\Campaign\Name, the campaign folder Maps\Campaign, and the
// name Name\Name.map inside of it.
static Bool splitMapPath(CWnd *parent, CString& mapFolder, CString& campaignFolder, CString& relativeMap)
{
	CWorldBuilderDoc *pDoc = CWorldBuilderDoc::GetActiveDoc();
	const CString path = pDoc ? pDoc->getMapPath() : CString("");
	const Int fileSlash = path.ReverseFind('\\');
	if (fileSlash >= 0)
	{
		mapFolder = path.Left(fileSlash);
		const Int folderSlash = mapFolder.ReverseFind('\\');
		if (folderSlash >= 0)
		{
			campaignFolder = mapFolder.Left(folderSlash);
			relativeMap = path.Mid(folderSlash + 1);
			return true;
		}
	}
	parent->MessageBox("Save the map first. The settings are stored in a file next to it.", "Coop Files", MB_OK | MB_ICONINFORMATION);
	return false;
}

// The campaign with this map, like CampaignManager::setMissionByMap.
static Bool findCampaignOfMap(const CoopIniFile& file, const CString& relativeMap, CoopIniBlock& campaign)
{
	CoopIniBlockVec campaigns, missions;
	file.getBlocks("Campaign", campaigns);
	for (size_t c = 0; c < campaigns.size(); c++)
	{
		file.getMissions(campaigns[c], missions);
		for (size_t m = 0; m < missions.size(); m++)
		{
			if (file.getField(missions[m], "Map").CompareNoCase(relativeMap) == 0)
			{
				campaign = campaigns[c];
				return true;
			}
		}
	}
	return false;
}

static void getDefaults(CStringVec& values, CStringVec& from)
{
	values.resize(NUM_SETTINGS);
	from.resize(NUM_SETTINGS);
	for (Int i = 0; i < NUM_SETTINGS; i++)
	{
		values[i] = s_settings[i].m_default;
		from[i] = "Game default";
	}
}

void CoopFiles::editMapSettings(CWnd *parent)
{
	CString mapFolder, campaignFolder, relativeMap;
	if (!splitMapPath(parent, mapFolder, campaignFolder, relativeMap))
		return;
	CoopIniFile file;
	if (!openFile(file, mapFolder + "\\" + MAP_FILE_NAME, parent))
		return;

	CStringVec inherited, inheritedFrom;
	getDefaults(inherited, inheritedFrom);
	CString info = "What this map does not set is taken from the game defaults, because it is not in a coop campaign.";
	CoopIniFile campaignFile;
	CoopIniBlock campaign;
	if (campaignFile.load(campaignFolder + "\\" + CAMPAIGN_FILE_NAME) && findCampaignOfMap(campaignFile, relativeMap, campaign))
	{
		info = "What this map does not set is taken from the campaign " + campaign.m_name + ".";
		CStringVec campaignValues(NUM_SETTINGS);
		readSettings(campaignFile, campaign, campaignValues);
		for (Int i = 0; i < NUM_SETTINGS; i++)
		{
			if (campaignValues[i].IsEmpty())
				continue;
			inherited[i] = campaignValues[i];
			inheritedFrom[i] = "Campaign";
		}
	}

	CStringVec oldValues(NUM_SETTINGS);
	CoopIniBlockVec blocks;
	file.getBlocks("CoopMap", blocks);
	if (!blocks.empty())
		readSettings(file, blocks.back(), oldValues);

	CoopSettingsDialog dlg("Coop Map Settings", info + "\nOK saves them to " + file.getPath(), oldValues, inherited, inheritedFrom, parent);
	if (dlg.DoModal() != IDOK)
		return;

	for (Int s = 0; s < NUM_SETTINGS; s++)
	{
		const CString value = dlg.getValues()[s];
		if (value == oldValues[s])
			continue;
		file.getBlocks("CoopMap", blocks);
		if (blocks.empty())
		{
			CStringVec lines;
			if (file.isEmpty())
			{
				lines.push_back("; Coop settings for this map only. Everything that is not set here is taken from the");
				lines.push_back("; campaigncoop.ini one folder above. In LAN games the files of the host count.");
			}
			lines.push_back("");
			lines.push_back("CoopMap");
			lines.push_back("End");
			file.append(lines);
			file.getBlocks("CoopMap", blocks);
		}
		file.setField(blocks.back(), s_settings[s].m_key, value, true);
	}
	saveFile(file, parent);
}

void CoopFiles::editCampaign(CWnd *parent)
{
	CString mapFolder, campaignFolder, relativeMap;
	if (!splitMapPath(parent, mapFolder, campaignFolder, relativeMap))
		return;
	if (campaignFolder.Mid(campaignFolder.ReverseFind('\\') + 1).CompareNoCase("Maps") == 0)
	{
		parent->MessageBox("The maps of a campaign share a folder, like Maps\\ChinaCoop\\CHI01_Coop\\CHI01_Coop.map.\n\n"
			"Move the folder of this map into a campaign folder and open it from there.", "Coop Files", MB_OK | MB_ICONINFORMATION);
		return;
	}
	CoopIniFile file;
	if (!openFile(file, campaignFolder + "\\" + CAMPAIGN_FILE_NAME, parent))
		return;
	CoopCampaignDialog dlg(file, relativeMap, parent);
	if (dlg.DoModal() == IDOK)
		saveFile(file, parent);
}

/////////////////////////////////////////////////////////////////////////////
// CoopSettingsDialog dialog

CoopSettingsDialog::CoopSettingsDialog(const CString& title, const CString& info, const CStringVec& values,
		const CStringVec& inherited, const CStringVec& inheritedFrom, CWnd* pParent /*=NULL*/) :
	CDialog(CoopSettingsDialog::IDD, pParent),
	m_title(title),
	m_info(info),
	m_values(values),
	m_inherited(inherited),
	m_inheritedFrom(inheritedFrom),
	m_filling(false)
{
}

BEGIN_MESSAGE_MAP(CoopSettingsDialog, CDialog)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_COOPSET_LIST, OnItemChanged)
	ON_NOTIFY(NM_DBLCLK, IDC_COOPSET_LIST, OnDblclkList)
	ON_CBN_SELCHANGE(IDC_COOPSET_CHOICE, OnSelchangeValue)
	ON_EN_CHANGE(IDC_COOPSET_NUMBER, OnChangeValue)
END_MESSAGE_MAP()

BOOL CoopSettingsDialog::OnInitDialog()
{
	CDialog::OnInitDialog();
	SetWindowText(m_title);
	SetDlgItemText(IDC_COOPSET_INFO, m_info);

	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOPSET_LIST);
	list->SendMessage(LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
	CRect rect;
	list->GetClientRect(&rect);
	const Int width = rect.Width() - ::GetSystemMetrics(SM_CXVSCROLL);
	list->InsertColumn(0, "Setting", LVCFMT_LEFT, width * 54 / 100);
	list->InsertColumn(1, "Value", LVCFMT_LEFT, width * 20 / 100);
	list->InsertColumn(2, "Set by", LVCFMT_LEFT, width * 26 / 100);
	for (Int i = 0; i < NUM_SETTINGS; i++)
	{
		list->InsertItem(i, s_settings[i].m_title);
		showRow(i);
	}
	list->SetItemState(0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	showSelected();
	return TRUE;
}

Int CoopSettingsDialog::getSelected()
{
	return ((CListCtrl*)GetDlgItem(IDC_COOPSET_LIST))->GetNextItem(-1, LVNI_SELECTED);
}

void CoopSettingsDialog::showRow(Int row)
{
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOPSET_LIST);
	const Bool isSet = !m_values[row].IsEmpty();
	list->SetItemText(row, 1, isSet ? m_values[row] : m_inherited[row]);
	list->SetItemText(row, 2, isSet ? CString("This file") : m_inheritedFrom[row]);
}

void CoopSettingsDialog::showSelected()
{
	const Int row = getSelected();
	CComboBox *choice = (CComboBox*)GetDlgItem(IDC_COOPSET_CHOICE);
	CWnd *number = GetDlgItem(IDC_COOPSET_NUMBER);
	const Bool isNumber = row >= 0 && s_settings[row].m_type == SETTING_PERCENT;
	choice->ShowWindow(isNumber ? SW_HIDE : SW_SHOW);
	choice->EnableWindow(row >= 0);
	number->ShowWindow(isNumber ? SW_SHOW : SW_HIDE);

	m_filling = true;
	choice->ResetContent();
	CString label, help;
	if (row >= 0)
	{
		help = s_settings[row].m_help;
		if (isNumber)
		{
			label = "Percent:";
			help += "\nLeave it empty to not set it. Then " + m_inherited[row] + " is used.";
			number->SetWindowText(m_values[row]);
		}
		else
		{
			label = "Value:";
			choice->AddString("Not set (" + m_inherited[row] + ")");
			Int selected = 0;
			for (Int i = 0; i < getNumChoices(s_settings[row]); i++)
			{
				choice->AddString(getChoice(s_settings[row], i));
				if (m_values[row] == getChoice(s_settings[row], i))
					selected = i + 1;
			}
			choice->SetCurSel(selected);
		}
	}
	SetDlgItemText(IDC_COOPSET_LABEL, label);
	SetDlgItemText(IDC_COOPSET_HELP, help);
	m_filling = false;
}

void CoopSettingsDialog::OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	NM_LISTVIEW *change = (NM_LISTVIEW*)pNMHDR;
	if ((change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_SELECTED))
		showSelected();
	*pResult = 0;
}

// Goes to the next choice, or into the edit field.
void CoopSettingsDialog::OnDblclkList(NMHDR* /*pNMHDR*/, LRESULT* pResult)
{
	*pResult = 0;
	const Int row = getSelected();
	if (row < 0)
		return;
	if (s_settings[row].m_type == SETTING_PERCENT)
	{
		GotoDlgCtrl(GetDlgItem(IDC_COOPSET_NUMBER));
		return;
	}
	CComboBox *choice = (CComboBox*)GetDlgItem(IDC_COOPSET_CHOICE);
	choice->SetCurSel((choice->GetCurSel() + 1) % (getNumChoices(s_settings[row]) + 1));
	OnSelchangeValue();
}

void CoopSettingsDialog::OnSelchangeValue()
{
	const Int row = getSelected();
	const Int choice = ((CComboBox*)GetDlgItem(IDC_COOPSET_CHOICE))->GetCurSel();
	if (row < 0 || choice < 0)
		return;
	m_values[row] = choice == 0 ? "" : getChoice(s_settings[row], choice - 1);
	showRow(row);
}

void CoopSettingsDialog::OnChangeValue()
{
	const Int row = getSelected();
	if (m_filling || row < 0 || s_settings[row].m_type != SETTING_PERCENT)
		return;
	CString text;
	GetDlgItemText(IDC_COOPSET_NUMBER, text);
	m_values[row] = cleanValue(s_settings[row], text);	// keeps it in the range of the game
	showRow(row);
}

// Enter in the list goes to the value instead of closing the dialog.
void CoopSettingsDialog::OnOK()
{
	const Int row = getSelected();
	if (GetFocus() == GetDlgItem(IDC_COOPSET_LIST) && row >= 0)
		GotoDlgCtrl(GetDlgItem(s_settings[row].m_type == SETTING_PERCENT ? IDC_COOPSET_NUMBER : IDC_COOPSET_CHOICE));
	else
		CDialog::OnOK();
}

/////////////////////////////////////////////////////////////////////////////
// CoopCampaignDialog dialog

enum { FIELD_MOVIE = 0, FIELD_MOVIE_FILE = 1, FIELD_VOICE = 11, FIELD_VOICE_FILE = 12 };

// In the order of the controls from IDC_COOPCAMP_FIELD0 on. The files are not in the mission, but in blocks of their own.
static const char *const s_fieldKeys[CoopCampaignDialog::NUM_FIELDS] = { "IntroMovie", NULL, "ObjectiveLine0", "ObjectiveLine1",
	"ObjectiveLine2", "ObjectiveLine3", "ObjectiveLine4", "UnitNames0", "UnitNames1", "UnitNames2", "LocationNameLabel",
	"BriefingVoice", NULL, "VoiceLength" };

// The game splits values at these, and a semicolon begins a comment.
static Bool isOneWord(const CString& text)
{
	return text.FindOneOf(" \t;=\"") < 0;
}

CoopCampaignDialog::CoopCampaignDialog(CoopIniFile& file, const CString& currentMap, CWnd* pParent /*=NULL*/) :
	CDialog(CoopCampaignDialog::IDD, pParent),
	m_file(file),
	m_currentMap(currentMap),
	m_settings(NUM_SETTINGS),
	m_oldSettings(NUM_SETTINGS),
	m_filling(false)
{
	m_folder = file.getPath().Left(file.getPath().ReverseFind('\\'));
}

BEGIN_MESSAGE_MAP(CoopCampaignDialog, CDialog)
	ON_BN_CLICKED(IDC_COOPCAMP_SETTINGS, OnSettings)
	ON_BN_CLICKED(IDC_COOPCAMP_UP, OnMoveUp)
	ON_BN_CLICKED(IDC_COOPCAMP_DOWN, OnMoveDown)
	ON_BN_CLICKED(IDC_COOPCAMP_REMOVE, OnRemove)
	ON_BN_CLICKED(IDC_COOPCAMP_ADD, OnAdd)
	ON_CONTROL_RANGE(EN_CHANGE, IDC_COOPCAMP_FIELD0, IDC_COOPCAMP_FIELD13, OnChangeField)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_COOPCAMP_LIST, OnItemChanged)
END_MESSAGE_MAP()

// Movies and voices that the game doesn't know yet are defined in the same file.
CString CoopCampaignDialog::getDefinedFile(const char *type, const CString& name) const
{
	CoopIniBlock block;
	if (name.IsEmpty() || !m_file.findBlock(type, name, block))
		return "";
	return m_file.getField(block, "Filename");
}

void CoopCampaignDialog::loadCampaign()
{
	CoopIniBlock campaign;
	if (!findCampaignOfMap(m_file, m_currentMap, campaign))
	{
		CoopIniBlockVec campaigns;
		m_file.getBlocks("Campaign", campaigns);
		if (campaigns.empty())
			return;
		campaign = campaigns[0];
	}
	m_campaign = campaign.m_name;
	readSettings(m_file, campaign, m_settings);
	m_oldSettings = m_settings;

	std::vector<Mission> loaded;
	CStringVec next;
	CoopIniBlockVec blocks;
	m_file.getMissions(campaign, blocks);
	for (size_t b = 0; b < blocks.size(); b++)
	{
		CoopIniBlock block;
		m_file.findMission(m_campaign, blocks[b].m_name, block);
		if (block.m_start != blocks[b].m_start)
			continue;		// replaced by a later one with the same name
		Mission mission;
		mission.m_name = block.m_name;
		mission.m_map = m_file.getField(block, "Map");
		for (Int f = 0; f < NUM_FIELDS; f++)
		{
			if (s_fieldKeys[f])
				mission.m_fields[f] = m_file.getField(block, s_fieldKeys[f]);
		}
		mission.m_fields[FIELD_MOVIE_FILE] = getDefinedFile("Video", mission.m_fields[FIELD_MOVIE]);
		mission.m_fields[FIELD_VOICE_FILE] = getDefinedFile("DialogEvent", mission.m_fields[FIELD_VOICE]);
		loaded.push_back(mission);
		next.push_back(m_file.getField(block, "NextMission"));
	}

	// Follow the missions from the first one on. The ones that are not linked come last.
	CString name = m_file.getField(campaign, "FirstMission");
	while (!loaded.empty())
	{
		Int index = -1;
		for (size_t n = 0; n < loaded.size() && index < 0; n++)
		{
			if (!name.IsEmpty() && loaded[n].m_name.CompareNoCase(name) == 0)
				index = n;
		}
		if (index < 0)
			index = 0;
		m_missions.push_back(loaded[index]);
		name = next[index];
		loaded.erase(loaded.begin() + index);
		next.erase(next.begin() + index);
	}
}

BOOL CoopCampaignDialog::OnInitDialog()
{
	CDialog::OnInitDialog();
	loadCampaign();

	SetDlgItemText(IDC_COOPCAMP_INFO, "After a mission is won, the game goes on with the next one in this list. Text fields take labels, "
		"like OBJECT:Battlemaster or a label from the map.str of the map.\nOK saves the campaign to " + m_file.getPath());

	CComboBox *name = (CComboBox*)GetDlgItem(IDC_COOPCAMP_NAME);
	name->AddString("USA");
	name->AddString("China");
	name->AddString("GLA");
	name->SetWindowText(m_campaign.IsEmpty() ? CString("China") : m_campaign);

	CoopIniBlock campaign;
	if (!m_campaign.IsEmpty() && m_file.findBlock("Campaign", m_campaign, campaign))
		SetDlgItemText(IDC_COOPCAMP_TITLE, m_file.getField(campaign, "CampaignNameLabel"));

	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOPCAMP_LIST);
	list->SendMessage(LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
	CRect rect;
	list->GetClientRect(&rect);
	const Int width = rect.Width() - ::GetSystemMetrics(SM_CXVSCROLL);
	list->InsertColumn(0, "Mission", LVCFMT_LEFT, width * 38 / 100);
	list->InsertColumn(1, "Map", LVCFMT_LEFT, width * 62 / 100);

	Int select = 0;
	for (size_t i = 0; i < m_missions.size(); i++)
	{
		if (m_missions[i].m_map.CompareNoCase(m_currentMap) == 0)
			select = i;
	}
	fillList(select);
	fillMaps();
	return TRUE;
}

Int CoopCampaignDialog::getSelected()
{
	return ((CListCtrl*)GetDlgItem(IDC_COOPCAMP_LIST))->GetNextItem(-1, LVNI_SELECTED);
}

void CoopCampaignDialog::fillList(Int select)
{
	m_filling = true;
	CListCtrl *list = (CListCtrl*)GetDlgItem(IDC_COOPCAMP_LIST);
	list->DeleteAllItems();
	for (size_t i = 0; i < m_missions.size(); i++)
	{
		CString text = m_missions[i].m_map;
		if (::GetFileAttributes(m_folder + "\\" + text) == 0xFFFFFFFF)
			text = "MISSING: " + text;
		list->InsertItem(i, m_missions[i].m_name);
		list->SetItemText(i, 1, text);
	}
	if (select >= (Int)m_missions.size())
		select = (Int)m_missions.size() - 1;
	if (select >= 0)
	{
		list->SetItemState(select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		list->EnsureVisible(select, FALSE);
	}
	m_filling = false;
	showMission();
}

// The maps in the folder of the campaign that are no mission yet.
void CoopCampaignDialog::fillMaps()
{
	CComboBox *combo = (CComboBox*)GetDlgItem(IDC_COOPCAMP_MAPS);
	combo->ResetContent();
	WIN32_FIND_DATA data;
	HANDLE find = ::FindFirstFile(m_folder + "\\*", &data);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			const CString name = data.cFileName;
			if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..")
				continue;
			const CString map = name + "\\" + name + ".map";
			if (::GetFileAttributes(m_folder + "\\" + map) == 0xFFFFFFFF)
				continue;
			Bool used = false;
			for (size_t i = 0; i < m_missions.size(); i++)
			{
				if (m_missions[i].m_map.CompareNoCase(map) == 0)
					used = true;
			}
			if (!used)
				combo->AddString(map);
		} while (::FindNextFile(find, &data));
		::FindClose(find);
	}
	const Int current = combo->FindStringExact(-1, m_currentMap);	// ignores the case
	combo->SetCurSel(current >= 0 ? current : 0);
	GetDlgItem(IDC_COOPCAMP_ADD)->EnableWindow(combo->GetCount() > 0);
}

void CoopCampaignDialog::showMission()
{
	const Int selected = getSelected();
	m_filling = true;
	for (Int f = 0; f < NUM_FIELDS; f++)
	{
		CWnd *field = GetDlgItem(IDC_COOPCAMP_FIELD0 + f);
		field->SetWindowText(selected >= 0 ? m_missions[selected].m_fields[f] : CString(""));
		field->EnableWindow(selected >= 0);
	}
	m_filling = false;
	GetDlgItem(IDC_COOPCAMP_UP)->EnableWindow(selected > 0);
	GetDlgItem(IDC_COOPCAMP_DOWN)->EnableWindow(selected >= 0 && selected + 1 < (Int)m_missions.size());
	GetDlgItem(IDC_COOPCAMP_REMOVE)->EnableWindow(selected >= 0);
}

void CoopCampaignDialog::OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	NM_LISTVIEW *change = (NM_LISTVIEW*)pNMHDR;
	if (!m_filling && (change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_SELECTED))
		showMission();
	*pResult = 0;
}

void CoopCampaignDialog::OnChangeField(UINT id)
{
	const Int selected = getSelected();
	if (m_filling || selected < 0)
		return;
	const Int field = id - IDC_COOPCAMP_FIELD0;
	CString text;
	GetDlgItemText(id, text);
	text.TrimLeft();
	text.TrimRight();
	m_missions[selected].m_fields[field] = text;

	// Show the file of a movie or voice that is already defined.
	if (field == FIELD_MOVIE || field == FIELD_VOICE)
		SetDlgItemText(id + 1, getDefinedFile(field == FIELD_MOVIE ? "Video" : "DialogEvent", text));
}

void CoopCampaignDialog::OnSettings()
{
	CStringVec defaults, from;
	getDefaults(defaults, from);
	CoopSettingsDialog dlg("Coop Campaign Settings", "These count for all maps of the campaign. The Map Settings of a single map can replace them.\n"
		"They are saved when you press OK in the campaign window.", m_settings, defaults, from, this);
	if (dlg.DoModal() == IDOK)
		m_settings = dlg.getValues();
}

void CoopCampaignDialog::move(Int offset)
{
	const Int from = getSelected();
	const Int to = from + offset;
	if (from < 0 || to < 0 || to >= (Int)m_missions.size())
		return;
	const Mission mission = m_missions[from];
	m_missions[from] = m_missions[to];
	m_missions[to] = mission;
	fillList(to);
}

void CoopCampaignDialog::OnMoveUp()
{
	move(-1);
}

void CoopCampaignDialog::OnMoveDown()
{
	move(1);
}

void CoopCampaignDialog::OnRemove()
{
	const Int selected = getSelected();
	if (selected < 0)
		return;
	m_removed.push_back(m_missions[selected].m_name);
	m_missions.erase(m_missions.begin() + selected);
	fillList(selected);
	fillMaps();
}

void CoopCampaignDialog::OnAdd()
{
	CComboBox *combo = (CComboBox*)GetDlgItem(IDC_COOPCAMP_MAPS);
	if (combo->GetCurSel() < 0)
		return;
	Mission mission;
	combo->GetLBText(combo->GetCurSel(), mission.m_map);
	if (!isOneWord(mission.m_map))
	{
		MessageBox("The campaign file can't have spaces in the names of maps. Rename the map and its folder first:\n\n" + mission.m_map,
			"Coop Campaign", MB_OK | MB_ICONINFORMATION);
		return;
	}

	// The first number that is free, also in the file.
	Bool used = true;
	for (Int number = 1; used; number++)
	{
		mission.m_name.Format("Mission%02d", number);
		CoopIniBlock block;
		used = m_file.findMission(m_campaign, mission.m_name, block);
		for (size_t i = 0; i < m_missions.size(); i++)
		{
			if (m_missions[i].m_name.CompareNoCase(mission.m_name) == 0)
				used = true;
		}
	}
	m_missions.push_back(mission);
	fillList((Int)m_missions.size() - 1);
	fillMaps();
}

void CoopCampaignDialog::defineFile(const char *type, const CString& name, const CString& fileName)
{
	if (name.IsEmpty() || fileName.IsEmpty() || fileName == getDefinedFile(type, name))
		return;
	CoopIniBlock block;
	if (m_file.findBlock(type, name, block))
	{
		m_file.setField(block, "Filename", fileName, false);
		return;
	}
	CStringVec lines;
	lines.push_back(CString(type) + " " + name);
	lines.push_back("  Filename = " + fileName);
	if (strcmp(type, "DialogEvent") == 0)
		lines.push_back("  Type = ui everyone");
	lines.push_back("End");
	lines.push_back("");
	CoopIniBlock campaign;
	m_file.findBlock("Campaign", m_campaign, campaign);
	m_file.insertLines(campaign.m_start, lines);
}

// Returns false if something has to be corrected first.
Bool CoopCampaignDialog::saveCampaign()
{
	CString name, title;
	GetDlgItemText(IDC_COOPCAMP_NAME, name);
	GetDlgItemText(IDC_COOPCAMP_TITLE, title);
	name.TrimLeft();
	name.TrimRight();
	title.TrimLeft();
	title.TrimRight();
	if (name.IsEmpty() || !isOneWord(name) || !isOneWord(title))
	{
		MessageBox("The campaign needs a name. The name and the title label can't have spaces or any of ; = \"", "Coop Campaign", MB_OK | MB_ICONINFORMATION);
		return false;
	}
	CoopIniBlock block;
	if (name.CompareNoCase(m_campaign) != 0 && m_file.findBlock("Campaign", name, block))
	{
		MessageBox("The file already has another campaign with this name.", "Coop Campaign", MB_OK | MB_ICONINFORMATION);
		return false;
	}
	for (size_t i = 0; i < m_missions.size(); i++)
	{
		for (Int f = 0; f < NUM_FIELDS; f++)
		{
			if (isOneWord(m_missions[i].m_fields[f]))
				continue;
			fillList(i);
			GotoDlgCtrl(GetDlgItem(IDC_COOPCAMP_FIELD0 + f));
			MessageBox("This has to be a label or file name without spaces and without any of ; = \"", "Coop Campaign", MB_OK | MB_ICONINFORMATION);
			return false;
		}
	}
	if (m_campaign.IsEmpty() && m_missions.empty())
		return true;	// nothing to save yet

	CStringVec lines;
	if (m_campaign.IsEmpty())
	{
		if (m_file.isEmpty())
			lines.push_back("; Coop campaign. Same syntax as Data\\INI\\Campaign.ini, except that \"Map\" is relative to the folder of this file.");
		lines.push_back("");
		lines.push_back("Campaign " + name);
		lines.push_back("END");
		m_file.append(lines);
	}
	else if (name != m_campaign)
	{
		m_file.findBlock("Campaign", m_campaign, block);
		m_file.setBlockName(block, name);
	}
	m_campaign = name;

	m_file.findBlock("Campaign", m_campaign, block);
	if (title != m_file.getField(block, "CampaignNameLabel"))
		m_file.setField(block, "CampaignNameLabel", title, false);
	m_file.findBlock("Campaign", m_campaign, block);
	const CString first = m_missions.empty() ? CString("") : m_missions[0].m_name;
	if (first.CompareNoCase(m_file.getField(block, "FirstMission")) != 0)
		m_file.setField(block, "FirstMission", first, false);
	for (Int s = 0; s < NUM_SETTINGS; s++)
	{
		if (m_settings[s] == m_oldSettings[s])
			continue;
		m_file.findBlock("Campaign", m_campaign, block);
		m_file.setField(block, s_settings[s].m_key, m_settings[s], true);
	}

	for (size_t r = 0; r < m_removed.size(); r++)
	{
		while (m_file.findMission(m_campaign, m_removed[r], block))
			m_file.removeBlock(block);
	}

	for (size_t m = 0; m < m_missions.size(); m++)
	{
		const Mission& mission = m_missions[m];
		if (!m_file.findMission(m_campaign, mission.m_name, block))
		{
			lines.clear();
			lines.push_back("");
			lines.push_back("  Mission " + mission.m_name);
			lines.push_back("    Map " + mission.m_map);
			lines.push_back("  END");
			m_file.findBlock("Campaign", m_campaign, block);
			m_file.insertLines(block.m_end, lines);
			m_file.findMission(m_campaign, mission.m_name, block);
		}
		const CString next = m + 1 < m_missions.size() ? m_missions[m + 1].m_name : CString("");
		if (next.CompareNoCase(m_file.getField(block, "NextMission")) != 0)
			m_file.setField(block, "NextMission", next, false);
		for (Int key = 0; key < NUM_FIELDS; key++)
		{
			if (s_fieldKeys[key] == NULL)
				continue;
			m_file.findMission(m_campaign, mission.m_name, block);
			if (mission.m_fields[key] != m_file.getField(block, s_fieldKeys[key]))
				m_file.setField(block, s_fieldKeys[key], mission.m_fields[key], false);
		}
		defineFile("Video", mission.m_fields[FIELD_MOVIE], mission.m_fields[FIELD_MOVIE_FILE]);
		defineFile("DialogEvent", mission.m_fields[FIELD_VOICE], mission.m_fields[FIELD_VOICE_FILE]);
	}
	return true;
}

// Enter in the list goes to the fields instead of closing the dialog.
void CoopCampaignDialog::OnOK()
{
	if (GetFocus() == GetDlgItem(IDC_COOPCAMP_LIST) && getSelected() >= 0)
		GotoDlgCtrl(GetDlgItem(IDC_COOPCAMP_FIELD0));
	else if (saveCampaign())
		CDialog::OnOK();
}
