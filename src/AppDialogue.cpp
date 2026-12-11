// App: overworld dialogue and the NPC actions that run when it closes.
#include "App.hpp"
#include "GameFlags.hpp"
#include "ItemDatabase.hpp"
#include "NpcActions.hpp"
#include "PokemonDatabase.hpp"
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
    DialogueLine& line = m_CurrentDialogueLines[m_CurrentDialogueIndex];
    auto& party = m_Character->GetParty();
    const bool validMember = line.partyIndex >= 0 &&
                             line.partyIndex < static_cast<int>(party.size()) &&
                             party[line.partyIndex];

    switch (line.kind) {
        case DialogueLine::Kind::LearnMove:
            // A party member wants a 5th move: ask which one to forget.
            if (validMember) {
                m_FieldLearn = {};
                m_FieldLearn.active = true;
                m_FieldLearn.target = party[line.partyIndex];
                m_FieldLearn.move   = line.text;
                ShowFieldLearnPrompt();
                return;
            }
            line = DialogueLine("...");
            break;

        case DialogueLine::Kind::Evolve:
            // Evolve now and announce it.
            if (validMember) {
                auto& pkmn = party[line.partyIndex];
                const std::string oldName = pkmn->GetName();
                pkmn->ClearEvolutionCheck();
                if (PokemonDatabase::Evolve(*pkmn)) {
                    line = DialogueLine("What? " + oldName + " is evolving!");
                    m_CurrentDialogueLines.insert(
                        m_CurrentDialogueLines.begin() + m_CurrentDialogueIndex + 1,
                        DialogueLine("Congratulations! Your " + oldName + " evolved into " +
                                     pkmn->GetName() + "!"));
                } else {
                    line = DialogueLine(oldName + " looks happy.");
                }
            } else {
                line = DialogueLine("...");
            }
            break;

        case DialogueLine::Kind::Text:
            break;
    }

    SetDialogueText(m_CurrentDialogueLines[m_CurrentDialogueIndex].text);
}

// ==========================================
// FIELD "FORGET A MOVE?" PROMPT
// ==========================================

void App::ShowFieldLearnPrompt() {
    const auto& p = m_FieldLearn.target;
    if (!m_FieldLearn.choosing) {
        SetDialogueText(p->GetName() + " wants to learn " + m_FieldLearn.move + ",\n"
                        "but it already knows 4 moves.\n"
                        "Forget a move?  [Z] Yes  [X] No");
        return;
    }
    auto moves = p->GetMoves();
    auto cell = [&](int i) {
        std::string name = (i < static_cast<int>(moves.size())) ? moves[i] : "-";
        return std::string(i == m_FieldLearn.cursor ? "> " : "   ") + name;
    };
    SetDialogueText("Forget which move?  [Z] Forget  [X] Cancel\n" +
                    cell(0) + "        " + cell(1) + "\n" +
                    cell(2) + "        " + cell(3));
}

void App::ProcessFieldLearnPrompt() {
    auto& prompt = m_FieldLearn;
    const std::string name = prompt.target->GetName();
    auto finish = [&](const std::string& text) {
        prompt = {};
        m_CurrentDialogueLines[m_CurrentDialogueIndex] = text;   // the result replaces the prompt line
        SetDialogueText(text);
    };

    if (!prompt.choosing) {
        if (Util::Input::IsKeyDown(Util::Keycode::Z)) {
            prompt.choosing = true;
            prompt.cursor = 0;
            ShowFieldLearnPrompt();
        } else if (Util::Input::IsKeyDown(Util::Keycode::X) || Util::Input::IsKeyDown(Util::Keycode::ESCAPE)) {
            finish(name + " did not learn " + prompt.move + ".");
        }
        return;
    }

    const int count = static_cast<int>(prompt.target->GetMoves().size());
    bool moved = false;
    if (Util::Input::IsKeyDown(Util::Keycode::UP) || Util::Input::IsKeyDown(Util::Keycode::DOWN)) {
        prompt.cursor = (prompt.cursor + 2) % 4;
        moved = true;
    } else if (Util::Input::IsKeyDown(Util::Keycode::LEFT) || Util::Input::IsKeyDown(Util::Keycode::RIGHT)) {
        prompt.cursor += (prompt.cursor % 2 == 0) ? 1 : -1;
        moved = true;
    } else if (Util::Input::IsKeyDown(Util::Keycode::Z) && prompt.cursor < count) {
        std::string forgotten = prompt.target->ReplaceMove(prompt.cursor, prompt.move);
        finish("1, 2, and... Poof!\n" + name + " forgot " + forgotten + " and learned " + prompt.move + "!");
        return;
    } else if (Util::Input::IsKeyDown(Util::Keycode::X) || Util::Input::IsKeyDown(Util::Keycode::ESCAPE)) {
        finish(name + " did not learn " + prompt.move + ".");
        return;
    }
    if (moved) ShowFieldLearnPrompt();
}

// ==========================================
// DIALOGUE STATE
// ==========================================

void App::ProcessDialogueState() {
    // Prompts that take all input while they are open
    if (m_PendingStarterConfirm) {
        ProcessStarterConfirm();
        return;
    }
    if (m_FieldLearn.active) {
        ProcessFieldLearnPrompt();
        return;
    }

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

void App::ProcessStarterConfirm() {
    const bool yes = Util::Input::IsKeyDown(Util::Keycode::Z);
    const bool no  = Util::Input::IsKeyDown(Util::Keycode::X) ||
                     Util::Input::IsKeyDown(Util::Keycode::ESCAPE);
    if (!yes && !no) return;

    m_PokemonMenu->Hide();   // the preview overlay
    m_PendingStarterConfirm = false;
    if (yes) {
        m_Character->AddPokemon(m_StarterToGive);
        GameFlags::Set("chosen_starter", true);
        LOG_INFO("Player selected starter: {}", m_StarterToGive->GetName());
        ShowDialogue({"Received " + m_StarterToGive->GetName() + "! Take good care of it!"});
    } else {
        ShowDialogue({"You decided not to choose " + m_StarterToGive->GetName() + "."});
    }
    m_StarterToGive.reset();
}

// ==========================================
// NPC ACTIONS
// ==========================================

void App::InitActions() {
    RegisterEngineActions(m_Actions, *this);
    NpcActions::RegisterPokemonActions(m_Actions, *this);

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

void App::SetRespawnPointHere() {
    m_LastHealMapPath = m_Map->GetCurrentLevelPath();
    m_LastHealX       = m_Character->GetGridX();
    m_LastHealY       = m_Character->GetGridY();
    m_HasHealLocation = true;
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

void App::StartTrainerBattle(const ActionArgs& args) {
    // Paid out by ProcessBattleState if the player wins.
    m_PendingRewardItem     = args.rewardItem;
    m_PendingRewardQty      = args.rewardQty;
    m_PendingRewardMoney    = args.rewardMoney;
    m_PendingBattleFlag     = args.flag;
    m_PendingRewardCategory = args.rewardCategory;

    m_Character->SetVisible(false);
    m_Map->SetVisible(false);
    m_BattleUI->StartTrainerBattle(m_Character->GetParty(), args.party, m_PendingBattleFlag);

    // Music for this trainer's flag, else the default battle music
    std::string battleTrack = GetMapBGM(args.flag);
    if (battleTrack == GetMapBGM("DEFAULT")) battleTrack = GetMapBGM("DEFAULT_BATTLE");
    PlayBGM(battleTrack);

    m_CurrentState = State::BATTLE;
}

void App::Warp(const std::string& mapFile, int x, int y) {
    m_Map->LoadLevel(ResourcePaths::Root() + "/maps/" + mapFile);
    m_Map->LoadConnections(ResourcePath("/maps/connections.txt"));
    m_Character->SetGridPosition(x, y);
    m_Map->WarpTo(x, y);
    m_Character->StopMoving();
    m_Character->ClearDoorFlag();
}

void App::OfferStarter(std::shared_ptr<Pokemon> starter) {
    // Show the Pokemon and ask; ProcessStarterConfirm handles the answer.
    m_StarterToGive = starter;
    m_PendingStarterConfirm = true;
    m_PokemonMenu->ShowPreview(*starter);
    OpenDialogue({"Do you want to choose " + starter->GetName() + "? [Z] Yes  [X] No"}, nullptr);
}
