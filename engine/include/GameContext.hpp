#pragma once
// The game state that game rules read and change: story flags, the player's
// inventory and money, and the state of game modules (e.g. the detective
// game's Casebook). New rules take a GameContext& instead of reading globals
// or App, so tests can build one without a window.
//
// Flags are still stored in GameFlags::Flags (old code reads them there); the
// player Character is owned by App.
#include "RandomService.hpp"
#include "Item.hpp"
#include <deque>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

class Character;

// Something that happened in the game, for triggers (triggers.json): a type
// ("MapEntered", "NpcTalkedTo", ...) and named string fields ({"map": "Study"}).
// The engine's event types and their fields are registered in Rules.
struct GameEvent {
    std::string type;
    std::map<std::string, std::string> fields;
    size_t from = 0;   // of the triggers, in file order, the first that hasn't had it (Triggers::HandleNext)
    bool loaded = false;   // from loading a save: the player was there already (Triggers::Fire)
    bool operator==(const GameEvent& o) const { return type == o.type && fields == o.fields; }
};

// State that belongs to one game module, saved in its own section of the
// save file ("modules": { "<SaveKey>": ... }).
class GameModule {
public:
    virtual ~GameModule() = default;
    // Section name in the save file; unique per module.
    virtual std::string SaveKey() const = 0;
    virtual nlohmann::json Save() const = 0;
    // `data` is what Save() wrote. May throw nlohmann::json::exception on bad data.
    virtual void Load(const nlohmann::json& data) = 0;
    // Back to the state of a new game.
    virtual void Reset() = 0;
    // What the rules can tell apart, for comparing two states (StorySearch):
    // the same key means the same behaviour. By default the save section; a
    // module that keeps an order only for show (clues in the order found)
    // leaves it out, or every order of play would be another state.
    virtual nlohmann::json StateKey() const { return Save(); }
};

class GameContext {
public:
    explicit GameContext(Character& player) : m_Player(&player) {}

    Character& Player() const { return *m_Player; }

    // ---- Story flags ----
    bool Flag(const std::string& name) const;
    // Every flag that has been set or cleared, by name.
    std::map<std::string, bool> Flags() const;
    void SetFlag(const std::string& name, bool value = true);
    void ClearFlags();
    // Replaces every flag with `flags`, without events (a search putting a state back).
    void RestoreFlags(const std::map<std::string, bool>& flags);
    // For a save made before a flag was renamed (story.json's "was"): its value
    // moves from `from` to `to`, without events; `to` keeps a value of its own.
    void RenameFlag(const std::string& from, const std::string& to);

    // ---- Inventory and money (the player's) ----
    int ItemCount(const std::string& item) const;
    void GiveItem(const std::string& item, ItemCategory category, int amount = 1);
    // False (and nothing taken) if the player has fewer than `amount`.
    bool TakeItem(const std::string& item, int amount = 1);
    int Money() const;

    RandomService& Random() { return m_Random; }

    // ---- Events ----
    // SetFlag (when the value changes) and GiveItem emit events themselves.
    void Emit(GameEvent event);
    // The events since the last call, oldest first.
    std::vector<GameEvent> TakeEvents();
    // The oldest event waiting, to change or to take away; there must be one.
    GameEvent& NextEvent() { return m_Events.front(); }
    void DropEvent() { m_Events.erase(m_Events.begin()); }
    bool HasEvents() const { return !m_Events.empty(); }
    // Marks every event waiting as one that loading a save sent.
    void MarkEventsLoaded() {
        for (auto& e : m_Events) e.loaded = true;
    }
    // The events waiting, oldest first, without taking them.
    const std::vector<GameEvent>& Events() const { return m_Events; }
    // Keeps the last `count` events emitted (0, the default: none), for a tool
    // that shows what happened (the developer overlay); taking them doesn't
    // forget them here.
    void KeepRecent(size_t count);
    const std::deque<GameEvent>& Recent() const { return m_Recent; }   // oldest first
    size_t Emitted() const { return m_Emitted; }   // every event emitted since KeepRecent

    // ---- Game modules ----
    // Takes ownership; returns the module. A second module with the same
    // SaveKey replaces the first.
    template <class T> T& AddModule(std::unique_ptr<T> module) {
        T& ref = *module;
        AddModuleImpl(std::move(module));
        return ref;
    }
    // The module of type T, or nullptr.
    template <class T> T* GetModule() const {
        for (const auto& m : m_Modules)
            if (auto* p = dynamic_cast<T*>(m.get())) return p;
        return nullptr;
    }

    // Each module's Save(), keyed by SaveKey().
    std::map<std::string, nlohmann::json> SaveModules() const;
    // Each module's StateKey(), keyed by SaveKey().
    std::map<std::string, nlohmann::json> StateKeys() const;
    // Resets every module, then loads the sections present in `sections`.
    // Sections without a module are ignored (logged). Returns false if a
    // module rejected its data; that module is left reset.
    bool LoadModules(const std::map<std::string, nlohmann::json>& sections);
    void ResetModules();

private:
    void AddModuleImpl(std::unique_ptr<GameModule> module);

    Character* m_Player;
    RandomService m_Random;
    std::vector<GameEvent> m_Events;
    std::deque<GameEvent> m_Recent;
    size_t m_KeepRecent = 0, m_Emitted = 0;
    std::vector<std::unique_ptr<GameModule>> m_Modules;
};

// Puts the flags back as they were when it was made. Flags live in one store
// for the whole program (GameFlags), so a tool that plays a story on the side
// (StorySearch) must leave them as it found them.
class FlagsGuard {
public:
    explicit FlagsGuard(GameContext& game) : m_Game(game), m_Flags(game.Flags()) {}
    ~FlagsGuard() { m_Game.RestoreFlags(m_Flags); }
    FlagsGuard(const FlagsGuard&) = delete;
    FlagsGuard& operator=(const FlagsGuard&) = delete;

private:
    GameContext& m_Game;
    std::map<std::string, bool> m_Flags;
};
