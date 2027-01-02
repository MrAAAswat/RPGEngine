#pragma once
// The game's rules for a window that stays open while the game's files change (the
// studio). They are made again when a data file they are read from changes, so the
// forms offer an ending or a conversation made a moment ago. While such a file isn't
// whole JSON (half typed, most likely) the last ones stay. npcs.json, triggers.json,
// zones.json and the maps aren't among those files: the rules read nothing in them.
#include "ContentTools.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

class LiveRules {
public:
    // `root`: the Resources folder the game is read from (ResourcePaths::Root()).
    explicit LiveRules(std::string root);

    const ContentTools::GameRuleSet& Get() const { return *m_Rules; }
    // Looks at the files. True if the rules were made again: what points into the ones
    // before has to take the new ones now (they are kept until the next time).
    bool Poll();

    // The first data file under `root` that isn't whole JSON, and where: "story.json isn't
    // valid JSON (line 3)"; "" if they all are. Files named in `but` aren't looked at.
    static std::string Broken(const std::string& root, const std::set<std::string>& but = {});

private:
    using Stamps = std::map<std::string, std::pair<std::uintmax_t, long long>>;   // file -> size, time
    Stamps Now() const;
    void Make();

    std::string m_Root;
    Stamps m_Stamps;
    std::unique_ptr<ContentTools::GameRuleSet> m_Rules, m_Before;
};
