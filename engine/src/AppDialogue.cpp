// App: overworld dialogue and the NPC actions that run when it closes.
#include "App.hpp"
#include "GameInput.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"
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
    // A scripted run uses a fixed seed, so NPCs wander the same way every time.
    m_Game->Random().Seed(GameInput::IsScripted() ? 1u : std::random_device{}());
    std::vector<std::string> errors;
    SetUpGame(*m_Definition, *m_Game, m_Rules, m_Dialogues, *this, errors);
    m_Story = m_Game->GetModule<Story>();
    m_Triggers = &m_Game->AddModule(std::make_unique<Triggers>());
    m_Triggers->Define(LoadDataFile("triggers.json", errors), m_Rules, errors);
    m_Zones.Define(LoadDataFile("zones.json", errors), errors);
    m_Dialogue = std::make_unique<DialogueRunner>(m_Rules, *m_Game, m_Dialogues);
    for (const auto& error : errors) LOG_ERROR("{}", error);
    LOG_INFO("Triggers: {} loaded, {} situations in the story", m_Triggers->All().size(), m_Story->Situations().size());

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
        // Asked every round: a trigger of the last one may have warped the player into a zone.
        if (!m_Character->IsMoving())
            for (const auto& event : m_Zones.Enter(m_Map->Name(), m_Character->GetGridX(), m_Character->GetGridY())) m_Game->Emit(event);
        m_Story->Update(*m_Game, m_Rules);   // what the last round changed may reach a situation
        size_t events = m_Game->Events().size();
        if (events == 0) return;
        EffectResult result;
        // One thing at a time: after a trigger that opens something, the others wait until it closes.
        const auto opened = [this] { return m_CurrentState != State::UPDATE || !m_NextDialogue.empty(); };
        for (; events > 0 && !opened(); --events) m_Triggers->HandleNext(*m_Game, m_Rules, result, opened);
        ShowResult(result);
    }
    if (!m_Game->HasEvents()) return;
    // Name what is still pending so the looping triggers can be found.
    std::string pending;
    for (const auto& event : m_Game->Events()) {   // they stay there and run next frame
        pending += pending.empty() ? "" : ", ";
        pending += event.type;
        for (const auto& [field, value] : event.fields) pending += " " + field + "=" + value;
    }
    LOG_WARN("Triggers kept causing events for 8 rounds (a trigger loop?); waiting for the next frame: {}", pending);
}

std::map<std::string, int> App::BagCounts() const {
    std::map<std::string, int> counts;
    for (const auto& [name, data] : m_Character->GetInventory()) counts[name] = data.quantity;
    return counts;
}

void App::OpenShop(const std::vector<ShopItem>& items) {
    m_CurrentShopData.items = items;
    m_CurrentShopData.shopName = "Shop";
    m_ShopMenu->Open(m_CurrentShopData.items, BagCounts(), m_Character->GetMoney(), ItemDatabase::GetProperties);
    m_CurrentState = State::SHOP;
}

void App::Warp(const std::string& mapFile, int x, int y) {
    m_Map->LoadLevel(ResourcePaths::Root() + "/maps/" + mapFile);
    m_Map->LoadConnections(ResourcePath("/maps/connections.txt"));
    ArriveAt(x, y);
}
