#pragma once
// A moment of the story, for tools that show the world as it is then: which
// flags are set. Items, clues and the rest are none yet. Conditions that read
// them don't hold.
#include "Character.hpp"
#include "Rules.hpp"

#include <set>
#include <string>

class StoryState {
public:
    StoryState(const Rules& rules, std::set<std::string> flags);
    // Whether `conditions` (raw JSON, as in a data file) hold; false if they don't parse.
    bool Holds(const nlohmann::json& conditions) const;
    const std::set<std::string>& Flags() const { return m_Flags; }
    // "at the start" / "met_ta1, questioned_professor"
    std::string Label() const;

private:
    class Nobody : public Character {
    public:
        Nobody() : Character(0.0f, 0.0f) {}

    protected:
        void LoadSprites() override {}
    };
    const Rules& m_Rules;
    std::set<std::string> m_Flags;
    mutable Nobody m_Player;
    mutable GameContext m_Game{m_Player};
};
