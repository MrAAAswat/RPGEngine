// App: overworld dialogue and the NPC actions that run when it closes.
#include "App.hpp"
#include "Casebook.hpp"
#include "GameInput.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"
#include <fstream>
#include <utility>
#include <nlohmann/json.hpp>

// ==========================================
// DIALOGUE
// ==========================================

void App::TalkTo(const std::shared_ptr<NPC>& npc) {
    const NpcSpeech speech = npc->Interact(*m_Character, m_Rules, *m_Game);
    m_Game->Emit({"NpcTalkedTo", {{"npc", std::to_string(npc->GetId())}}});
    const DialogueTree* tree = m_Dialogues.Find(speech.dialogue);
    m_ActiveNPC = npc;
    m_CurrentState = State::DIALOGUE;
    if (tree ? m_Dialogue->Start(*tree) : m_Dialogue->Start(speech.lines)) m_DialogueScreen->Show(*m_Dialogue);
    else EndDialogue("");   // nothing to say: its effects still run
}

void App::ShowDialogue(const std::vector<std::string>& lines) {
    if (lines.empty()) return;
    m_StartMenu->SetVisible(false);
    m_ActiveNPC.reset();
    m_Dialogue->Start(lines);
    m_DialogueScreen->Show(*m_Dialogue);
    m_CurrentState = State::DIALOGUE;
}

void App::ProcessDialogueState() {
    const std::string tree = m_Dialogue->TreeId();
    if (!m_DialogueScreen->Update(*m_Dialogue)) return;

    // An effect of the tree opened a shop or a screen, or another dialogue: this one is over.
    const bool replaced = m_CurrentState != State::DIALOGUE || !m_NextDialogue.empty();
    if (m_Dialogue->Active() && !replaced) return;
    EndDialogue(tree);
}

void App::EndDialogue(const std::string& tree) {
    m_Dialogue->Stop();
    m_DialogueScreen->Hide();
    m_Map->SetPaused(false);

    // No NPC, or its level was unloaded while the box was open: nothing of its own to run.
    const std::shared_ptr<NPC> npc = m_ActiveNPC.lock();
    m_ActiveNPC.reset();
    GameEvent ended{"DialogueEnded", {}};
    if (!tree.empty()) ended.fields["dialogue"] = tree;
    Effects then;
    if (npc) {
        ended.fields["npc"] = std::to_string(npc->GetId());
        then = npc->GetThen();   // a copy: a warp destroys the NPC
        npc->SetLocked(false);
    }
    if (!ended.fields.empty()) m_Game->Emit(ended);   // a plain message isn't a dialogue
    RunEffects(then);
}

// ==========================================
// NPC ACTIONS
// ==========================================

void App::InitRules() {
    RegisterEngineRules(m_Rules, *this);
    // Detective game module (phase 6 moves the game's setup out of App).
    auto& casebook = m_Game->AddModule(std::make_unique<Casebook>());
    RegisterCasebookRules(m_Rules, casebook);

    RegisterDialogueRules(m_Rules, m_Dialogues, *this);
    m_Triggers = &m_Game->AddModule(std::make_unique<Triggers>());

    std::vector<std::string> errors;
    auto read = [&errors](const std::string& name) {
        std::ifstream file(ResourcePath("/data/" + name));
        try {
            return nlohmann::json::parse(file);
        } catch (const nlohmann::json::exception& e) {
            errors.push_back(name + ": " + e.what());
            return nlohmann::json();
        }
    };
    m_Dialogues.Define(read("dialogues.json"), m_Rules, errors);
    m_Dialogue = std::make_unique<DialogueRunner>(m_Rules, *m_Game, m_Dialogues);
    m_Triggers->Define(read("triggers.json"), m_Rules, errors);
    for (const auto& error : errors) LOG_ERROR("{}", error);
    LOG_INFO("Triggers: {} loaded", m_Triggers->All().size());

    m_Map->SetGame(m_Rules, *m_Game);   // loads npcs.json; logs its problems
}

void App::RunEffects(const Effects& effects) {
    // Effects that open something change the state; so may the dialogue that just ended.
    if (m_CurrentState == State::DIALOGUE) m_CurrentState = State::UPDATE;
    EffectResult result;
    m_Rules.Run(effects, *m_Game, result);
    ShowResult(result);
}

void App::ShowResult(const EffectResult& result) {
    const std::string next = std::exchange(m_NextDialogue, "");
    if (result.dialogue.empty() && next.empty()) return;
    if (m_CurrentState != State::UPDATE) {
        LOG_WARN("Effects said something while a menu opened; not shown: {}",
                 next.empty() ? result.dialogue.front() : "dialogue " + next);
        return;
    }
    const DialogueTree* tree = m_Dialogues.Find(next);
    if (!tree) {
        ShowDialogue(result.dialogue);
        return;
    }
    m_ActiveNPC.reset();
    if (!m_Dialogue->Start(*tree, result.dialogue)) return;
    m_DialogueScreen->Show(*m_Dialogue);
    m_CurrentState = State::DIALOGUE;
}

void App::ProcessEvents() {
    // Effects can cause more events; a few rounds settle chains, more is a loop.
    for (int round = 0; round < 8; ++round) {
        if (m_CurrentState != State::UPDATE) return;
        const auto events = m_Game->TakeEvents();
        if (events.empty()) return;
        EffectResult result;
        for (const auto& event : events) m_Triggers->Handle(event, *m_Game, m_Rules, result);
        ShowResult(result);
    }
    if (!m_Game->HasEvents()) return;
    // Name what is still pending so the looping triggers can be found.
    std::string pending;
    for (const auto& event : m_Game->TakeEvents()) {
        pending += pending.empty() ? "" : ", ";
        pending += event.type;
        for (const auto& [field, value] : event.fields) pending += " " + field + "=" + value;
        m_Game->Emit(event);   // put it back: it runs next frame
    }
    LOG_WARN("Triggers kept causing events for 8 rounds (a trigger loop?); waiting for the next frame: {}", pending);
}

void App::OpenShop(const std::vector<ShopItem>& items) {
    m_CurrentShopData.items = items;
    m_CurrentShopData.shopName = "Shop";
    auto getProps = [](const std::string& name) -> const ItemProperties& {
        return ItemDatabase::GetProperties(name);
    };
    m_ShopMenu->LoadBuyItems(m_CurrentShopData.items, getProps);
    m_ShopMenu->Show(ShopMenu::Mode::BUY, m_Character->GetMoney());
    m_CurrentState = State::SHOP;
}

void App::Warp(const std::string& mapFile, int x, int y) {
    m_Map->LoadLevel(ResourcePaths::Root() + "/maps/" + mapFile);
    m_Map->LoadConnections(ResourcePath("/maps/connections.txt"));
    m_Character->SetGridPosition(x, y);
    m_Map->WarpTo(x, y);
    m_Character->StopMoving();
    m_Character->ClearDoorFlag();
}
