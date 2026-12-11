// App: overworld dialogue and the NPC actions that run when it closes.
#include "App.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "Util/Input.hpp"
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
    if (!Util::Input::IsKeyDown(Util::Keycode::Z)) return;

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

    const ActionCall call = npc->GetActionCall();
    npc->SetLocked(false);
    RunNpcAction(call);
}

// ==========================================
// NPC ACTIONS
// ==========================================

void App::InitActions() {
    RegisterEngineActions(m_Actions, *this);

    // Every action named in npcs.json must have a handler.
    std::ifstream file(ResourcePath("/data/npcs.json"));
    try {
        const auto npcs = nlohmann::json::parse(file);
        for (const auto& error : CheckNpcActions(npcs, m_Actions)) LOG_ERROR("{}", error);
    } catch (const nlohmann::json::exception& e) {
        LOG_ERROR("npcs.json: {}", e.what());
    }
}

void App::RunNpcAction(const ActionCall& call) {
    m_CurrentState = State::UPDATE;   // handlers that open something change it
    if (call.name.empty()) return;

    const auto result = m_Actions.Run(call.name, *m_Game, call.args);
    if (!result) {
        LOG_ERROR("NPC action \"{}\" is not registered", call.name);
        return;
    }
    if (!result->dialogue.empty())
        OpenDialogue(std::vector<DialogueLine>(result->dialogue.begin(), result->dialogue.end()),
                     nullptr);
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
