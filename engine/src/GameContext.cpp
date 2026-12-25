#include "GameContext.hpp"
#include "Character.hpp"
#include "GameFlags.hpp"
#include "Util/Logger.hpp"

std::map<std::string, bool> GameContext::Flags() const {
    return {GameFlags::Flags.begin(), GameFlags::Flags.end()};
}

bool GameContext::Flag(const std::string& name) const { return GameFlags::Get(name); }

void GameContext::SetFlag(const std::string& name, bool value) {
    const bool changed = GameFlags::Get(name) != value;   // an unset flag counts as false
    GameFlags::Set(name, value);
    if (changed) Emit({"FlagChanged", {{"flag", name}, {"value", value ? "true" : "false"}}});
}

void GameContext::ClearFlags() { GameFlags::Flags.clear(); }

void GameContext::RestoreFlags(const std::map<std::string, bool>& flags) {
    GameFlags::Flags = {flags.begin(), flags.end()};
}

void GameContext::RenameFlag(const std::string& from, const std::string& to) {
    const auto it = GameFlags::Flags.find(from);
    if (it == GameFlags::Flags.end() || from == to) return;
    const bool value = it->second;
    GameFlags::Flags.erase(it);
    GameFlags::Flags.emplace(to, value);   // (does nothing if `to` has a value)
}

int GameContext::ItemCount(const std::string& item) const { return m_Player->GetItemCount(item); }

void GameContext::GiveItem(const std::string& item, ItemCategory category, int amount) {
    m_Player->AddItem(item, category, amount);
    Emit({"ItemObtained", {{"item", item}, {"count", std::to_string(amount)}}});
}

void GameContext::Emit(GameEvent event) {
    if (m_KeepRecent > 0) {
        ++m_Emitted;
        m_Recent.push_back(event);
        while (m_Recent.size() > m_KeepRecent) m_Recent.pop_front();
    }
    m_Events.push_back(std::move(event));
}

void GameContext::KeepRecent(size_t count) {
    m_KeepRecent = count;
    while (m_Recent.size() > m_KeepRecent) m_Recent.pop_front();
}

std::vector<GameEvent> GameContext::TakeEvents() {
    std::vector<GameEvent> events;
    events.swap(m_Events);
    return events;
}

bool GameContext::TakeItem(const std::string& item, int amount) {
    if (amount <= 0) return true;
    if (m_Player->GetItemCount(item) < amount) return false;
    return m_Player->RemoveItem(item, amount);
}

int GameContext::Money() const { return m_Player->GetMoney(); }

void GameContext::AddModuleImpl(std::unique_ptr<GameModule> module) {
    const std::string key = module->SaveKey();
    for (auto& existing : m_Modules) {
        if (existing->SaveKey() == key) {
            LOG_WARN("GameContext: module '{}' replaced", key);
            existing = std::move(module);
            return;
        }
    }
    m_Modules.push_back(std::move(module));
}

std::map<std::string, nlohmann::json> GameContext::SaveModules() const {
    std::map<std::string, nlohmann::json> sections;
    for (const auto& m : m_Modules) sections[m->SaveKey()] = m->Save();
    return sections;
}

std::map<std::string, nlohmann::json> GameContext::StateKeys() const {
    std::map<std::string, nlohmann::json> keys;
    for (const auto& m : m_Modules) keys[m->SaveKey()] = m->StateKey();
    return keys;
}

bool GameContext::LoadModules(const std::map<std::string, nlohmann::json>& sections) {
    ResetModules();
    bool ok = true;
    for (const auto& [key, data] : sections) {
        GameModule* module = nullptr;
        for (const auto& m : m_Modules)
            if (m->SaveKey() == key) module = m.get();
        if (!module) {
            LOG_WARN("Save has a '{}' section but no module uses it; ignoring it", key);
            continue;
        }
        try {
            module->Load(data);
        } catch (const nlohmann::json::exception& e) {
            LOG_ERROR("Save section '{}' is invalid ({}); starting it fresh", key, e.what());
            module->Reset();
            ok = false;
        }
    }
    return ok;
}

void GameContext::ResetModules() {
    for (auto& m : m_Modules) m->Reset();
}
