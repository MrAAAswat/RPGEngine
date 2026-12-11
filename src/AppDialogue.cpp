// App: overworld dialogue and the NPC actions that run when it closes.
#include "App.hpp"
#include "Casebook.hpp"
#include "GameInput.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"
#include <fstream>
#include <nlohmann/json.hpp>

// ==========================================
// DIALOGUE BOX
// ==========================================

void App::OpenDialogue(const std::vector<DialogueLine>& lines, std::shared_ptr<NPC> npc) {
    m_ActiveNPC = npc;
    m_CurrentDialogueLines = lines;
    m_CurrentDialogueIndex = 0;
    m_DialogueBoxUI->SetVisible(true);
    m_DialogueUI->SetVisible(true);
    m_CurrentState = State::DIALOGUE;
    if (!m_CurrentDialogueLines.empty()) ShowDialogueLine();
}

void App::ShowDialogue(const std::vector<DialogueLine>& lines) {
    if (lines.empty()) return;
    m_StartMenu->SetVisible(false);
    OpenDialogue(lines, nullptr);   // plain message: no NPC action afterwards
}

void App::SetDialogueText(const std::string& text) {
    m_DialogueText->SetText(text);
    float textHalfWidth = m_DialogueText->GetSize().x / 2.0f;
    m_DialogueUI->m_Transform.translation.x = -600.0f + textHalfWidth;
}

void App::ShowDialogueLine() {
    if (m_CurrentDialogueIndex >= m_CurrentDialogueLines.size()) return;
    SetDialogueText(m_CurrentDialogueLines[m_CurrentDialogueIndex].text);
}

// ==========================================
// DIALOGUE STATE
// ==========================================

void App::ProcessDialogueState() {
    if (!GameInput::IsKeyDown(Util::Keycode::Z)) return;

    // Next line
    if (!m_CurrentDialogueLines.empty() &&
        m_CurrentDialogueIndex < m_CurrentDialogueLines.size() - 1) {
        m_CurrentDialogueIndex++;
        ShowDialogueLine();
        return;
    }

    // Last line: close the box, then run the NPC's action (if any)
    m_DialogueBoxUI->SetVisible(false);
    m_DialogueUI->SetVisible(false);
    m_Map->SetPaused(false);

    // No NPC, or its level was unloaded while the box was open: nothing to run.
    std::shared_ptr<NPC> npc = m_ActiveNPC.lock();
    m_ActiveNPC.reset();
    if (!npc) {
        m_CurrentState = State::UPDATE;
        return;
    }

    const Effects then = npc->GetThen();   // a copy: a warp destroys the NPC
    npc->SetLocked(false);
    m_Game->Emit({"DialogueEnded", {{"npc", std::to_string(npc->GetId())}}});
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

    m_Triggers = &m_Game->AddModule(std::make_unique<Triggers>());
    std::vector<std::string> errors;
    std::ifstream file(ResourcePath("/data/triggers.json"));
    try {
        m_Triggers->Define(nlohmann::json::parse(file), m_Rules, errors);
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(std::string("triggers.json: ") + e.what());
    }
    for (const auto& error : errors) LOG_ERROR("{}", error);
    LOG_INFO("Triggers: {} loaded", m_Triggers->All().size());

    m_Map->SetGame(m_Rules, *m_Game);   // loads npcs.json; logs its problems
}

void App::RunEffects(const Effects& effects) {
    m_CurrentState = State::UPDATE;   // effects that open something change it
    EffectResult result;
    m_Rules.Run(effects, *m_Game, result);
    if (result.dialogue.empty()) return;
    if (m_CurrentState != State::UPDATE) {
        LOG_WARN("Effects said something while a menu opened; not shown: {}", result.dialogue.front());
        return;
    }
    OpenDialogue(std::vector<DialogueLine>(result.dialogue.begin(), result.dialogue.end()), nullptr);
}

void App::ProcessEvents() {
    // Effects can cause more events; a few rounds settle chains, more is a loop.
    for (int round = 0; round < 8; ++round) {
        if (m_CurrentState != State::UPDATE) return;
        const auto events = m_Game->TakeEvents();
        if (events.empty()) return;
        EffectResult result;
        for (const auto& event : events) m_Triggers->Handle(event, *m_Game, m_Rules, result);
        if (!result.dialogue.empty() && m_CurrentState == State::UPDATE)
            OpenDialogue(std::vector<DialogueLine>(result.dialogue.begin(), result.dialogue.end()), nullptr);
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
