#pragma once
// The map editor's window for one person: every field of their npcs.json
// entry, without JSON. Their name and looks, how they move and watch, when
// they appear, what they say and when, and what talking to them does (quest
// flags, through RuleFormWidget). Each change is one undo step
// (MapViewerModel::SetNpcField). Only ImGui; the rules are NpcEditor's and
// RuleForm's.
#include "MapViewerModel.hpp"
#include "Rules.hpp"

#include <string>
#include <vector>

class PersonWindow {
public:
    void Open(int id);
    void Close() { m_Open = false; }
    int Shown() const { return m_Open ? m_Id : 0; }
    void ReadAgain() { m_Generation = -1; }   // what it says hangs on rules that are new now
    const std::vector<std::string>& Problems() const { return m_Problems; }   // what the game refuses in the entry, as it says them
    // `flags`: every flag the story names, for the pickers. True if a file changed.
    bool Draw(MapViewerModel& model, const Rules& rules, const std::vector<std::string>& flags);

private:
    int m_Id = 0;
    bool m_Open = false;
    int m_Generation = -1;   // of what is below
    std::vector<std::string> m_Sprites, m_Warnings, m_Maps;
    std::vector<std::string> m_Problems;   // what the game refuses in the entry (ParseNpcRules), in plain words
};
