#include "TitleScreen.hpp"

#include "GameInput.hpp"
#include "SaveSystem.hpp"
#include "Util/Keycode.hpp"
#include "Util/Logger.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace {

constexpr float Z = 1.0f, LEFT = -560.0f, RIGHT = 60.0f, TOP = 300.0f;

// "maps/ExamOffice" -> "Exam Office"
std::string PrettyMapName(const std::string& path) {
    const std::string stem = fs::u8path(path).stem().u8string();
    std::string pretty;
    for (size_t i = 0; i < stem.size(); ++i) {
        const auto c = static_cast<unsigned char>(stem[i]), before = static_cast<unsigned char>(i > 0 ? stem[i - 1] : ' ');
        if (std::islower(before) && (std::isupper(c) || std::isdigit(c))) pretty += ' ';
        pretty += i == 0 ? static_cast<char>(std::toupper(static_cast<unsigned char>(stem[i]))) : stem[i];
    }
    return pretty.empty() ? "Somewhere" : pretty;
}

}  // namespace

TitleScreen::TitleScreen(std::shared_ptr<Util::Renderer> renderer, const std::string& title)
    : m_Page(Ui::Picture(*renderer, "/UI/PaperPage.png", 0, 0, Z)),
      m_Title(*renderer, 44, Z + 1),
      m_Name(*renderer, 34, Z + 1, 500),
      m_Text(*renderer, 28, Z + 1, 500, 40),
      m_Keys(*renderer, 22, Z + 1),
      m_List(*renderer, 28, Z + 1, 10, 40) {
    m_Title.Place(LEFT, TOP + 10);
    m_Name.Place(RIGHT, TOP - 72);
    m_Text.Place(RIGHT, TOP - 114);
    m_Keys.Place(LEFT, -288);
    m_List.Place(LEFT + 34, TOP - 74);
    m_Title.Set(title);
}

TitleScreen::Slot TitleScreen::Read(const std::string& path) {
    Slot slot;
    slot.path = path;
    std::ifstream file(fs::u8path(path));
    if (!file.is_open()) return slot;
    const auto save = nlohmann::json::parse(file, nullptr, false);
    slot.exists = true;   // also a broken one: it can be deleted
    if (!save.is_object()) {
        slot.map = "Can't be read";
        slot.about = "Starting it begins a new game. A copy of the broken save is kept.";
        return slot;
    }
    slot.map = PrettyMapName(save.value("mapPath", ""));
    const size_t items = save.contains("inventory") && save["inventory"].is_object() ? save["inventory"].size() : 0;
    slot.about = "Money: " + std::to_string(save.value("money", 0)) + ". " +
                 (items == 0 ? "Nothing in the bag." : std::to_string(items) + (items == 1 ? " thing" : " things") + " in the bag.");
    return slot;
}

void TitleScreen::Load() {
    m_Confirmed = m_SettingsRequested = m_Deleting = false;
    m_Slots.clear();
    int first = SaveSystem::MAX_SAVE_SLOTS;   // the first save; a new game if there is none
    for (int i = SaveSystem::MAX_SAVE_SLOTS - 1; i >= 0; --i) {
        m_Slots.insert(m_Slots.begin(), Read(SaveSystem::SlotPath(i)));
        if (m_Slots.front().exists) first = i;
    }
    m_Page->SetVisible(true);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(true);
    Show(first);
}

void TitleScreen::Hide() {
    m_Page->SetVisible(false);
    for (Ui::Label* label : {&m_Title, &m_Name, &m_Text, &m_Keys}) label->SetVisible(false);
    m_List.Hide();
}

void TitleScreen::Show(int selected) {
    std::vector<std::string> rows;
    for (size_t i = 0; i < m_Slots.size(); ++i)
        rows.push_back(std::to_string(i + 1) + ".  " + (m_Slots[i].exists ? m_Slots[i].map : "(empty)"));
    rows.push_back("New game");
    m_List.Show(rows, selected);
    Refresh();
}

int TitleScreen::GetSelectedSlot() const {
    const int row = m_List.Selected();
    return row < static_cast<int>(m_Slots.size()) ? row : -1;
}

void TitleScreen::Refresh() {
    const int slot = GetSelectedSlot();
    const bool save = slot >= 0 && m_Slots[static_cast<size_t>(slot)].exists;
    if (m_Deleting) {
        m_Name.Set("Tear it out?");
        m_Text.Set("This save is gone for good.");
        m_Keys.Set("Z: delete it     X: keep it");
        return;
    }
    m_Name.Set(save ? m_Slots[static_cast<size_t>(slot)].map : "A new case");
    m_Text.Set(save ? m_Slots[static_cast<size_t>(slot)].about
                    : slot >= 0 ? "Starts a new game and saves it here." : "Starts a new game. Saving it takes the first empty place.");
    m_Keys.Set(std::string("Up / Down: choose     Z: start     S: settings") + (save ? "     X: delete" : ""));
}

void TitleScreen::Update() {
    using Util::Keycode;
    m_Confirmed = m_SettingsRequested = false;
    if (m_Deleting) {
        const bool yes = GameInput::IsKeyDown(Keycode::Z);
        if (!yes && !GameInput::IsKeyDown(Keycode::X) && !GameInput::IsKeyDown(Keycode::ESCAPE)) return;
        const int row = m_List.Selected();
        if (yes) {
            Slot& slot = m_Slots[static_cast<size_t>(row)];
            std::error_code ec;
            fs::remove(fs::u8path(slot.path), ec);
            if (ec) LOG_ERROR("Can't delete {}: {}", slot.path, ec.message());
            slot = Read(slot.path);
        }
        m_Deleting = false;
        Show(row);
        return;
    }
    if (GameInput::IsKeyDown(Keycode::S)) {   // before the list, which reads S as "down"
        m_SettingsRequested = true;
        return;
    }
    if (m_List.Update()) Refresh();
    const int slot = GetSelectedSlot();
    if (GameInput::IsKeyDown(Keycode::Z)) m_Confirmed = true;
    else if (GameInput::IsKeyDown(Keycode::X) && slot >= 0 && m_Slots[static_cast<size_t>(slot)].exists) {
        m_Deleting = true;
        Refresh();
    }
}
