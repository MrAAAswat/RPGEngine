#include "StartMenu.hpp"
#include "GameInput.hpp"
#include "ResourcePaths.hpp"
#include "UiWidgets.hpp"
#include "ResourceManager.hpp"
#include "Util/Keycode.hpp"

StartMenu::StartMenu(std::shared_ptr<Util::Renderer> renderer, const GameDefinition& game)
    : m_Renderer(renderer), m_HasMoney(game.HasMoney())
{
    size_t at = 1;
    for (const auto& s : game.Screens())
        if (!s.menuLabel.empty()) m_Items.insert(m_Items.begin() + static_cast<std::ptrdiff_t>(at++), {s.menuLabel, Option::SCREEN, "", s.name});
    if (!game.HasBag()) m_Items.erase(m_Items.begin());
    // Background box
    m_BoxUI = std::make_shared<Util::GameObject>();
    auto boxImg = ResourceManager::GetImageStore().Get(ResourcePath("/UI/MenuBoxUI2.png"));
    m_BoxUI->SetDrawable(boxImg);
    m_BoxUI->SetZIndex(90.0f);
    m_BoxUI->m_Transform.scale = {BOX_SCALE_X, BOX_SCALE_X};
    m_BoxUI->m_Transform.translation = {BOX_POS_X, BOX_POS_Y};
    m_Renderer->AddChild(m_BoxUI);

    // Player info texts (invisible by default)
    m_MoneyText = std::make_shared<Util::Text>(
        ResourcePaths::Font("menu"), 24,
        "Money: $0", Util::Color(50, 50, 50));
    m_MoneyTextObj = std::make_shared<Util::GameObject>();
    m_MoneyTextObj->SetDrawable(m_MoneyText);
    m_MoneyTextObj->SetZIndex(91.0f);
    m_MoneyTextObj->SetVisible(false);
    m_Renderer->AddChild(m_MoneyTextObj);

    // Build menu options (text + icons)
    BuildMenuGraphics();

    // Cursor
    m_CursorUI = std::make_shared<Util::GameObject>();
    auto cursorImg = ResourceManager::GetImageStore().Get(ResourcePath("/UI/Cursor.png"));
    m_CursorUI->SetDrawable(cursorImg);
    m_CursorUI->SetZIndex(92.0f);
    m_CursorUI->m_Transform.scale = {2.5f, 2.5f};
    m_Renderer->AddChild(m_CursorUI);

    SetVisible(false);
}

// -------------------------------------------------------------------
// Create / recreate the menu options (icons + text)
// -------------------------------------------------------------------
void StartMenu::BuildMenuGraphics() {
    // Remove old items
    for (auto& go : m_ItemTexts)   m_Renderer->RemoveChild(go);
    for (auto& go : m_ItemSprites) m_Renderer->RemoveChild(go);
    m_ItemTexts.clear();
    m_ItemSprites.clear();

    const float spriteX   = TEXT_LEFT_MARGIN - 30.0f;   // icon sits to the left of text
    const float textBaseX = TEXT_LEFT_MARGIN;           // text starts here

    for (size_t i = 0; i < m_Items.size(); ++i) {
        const auto& item = m_Items[i];
        float y = OPTION_START_Y - static_cast<float>(i) * LINE_SPACING;

        // Icon (if a path is given)
        if (!item.iconPath.empty()) {
            auto spriteObj = std::make_shared<Util::GameObject>();
            auto img = ResourceManager::GetImageStore().Get(item.iconPath);
            if (img) {
                spriteObj->SetDrawable(img);
                spriteObj->m_Transform.scale = {SPRITE_SCALE, SPRITE_SCALE};
            }
            spriteObj->SetZIndex(91.0f);
            spriteObj->m_Transform.translation = {spriteX, y};
            m_Renderer->AddChild(spriteObj);
            m_ItemSprites.push_back(spriteObj);
        }

        // Text
        auto txt = std::make_shared<Util::Text>(
            ResourcePaths::Font("menu"), 32,
            item.label, Util::Color(50, 50, 50));
        auto go = std::make_shared<Util::GameObject>();
        go->SetDrawable(txt);
        go->SetZIndex(91.0f);
        float textW = txt->GetSize().x;
        go->m_Transform.translation = Ui::TextAt("menu", textBaseX + textW / 2.0f, y, txt->GetSize());
        m_Renderer->AddChild(go);
        m_ItemTexts.push_back(go);
    }
}

// -------------------------------------------------------------------
// Update player info text positions & content
// -------------------------------------------------------------------
void StartMenu::BuildInfoDisplay() {
    // Position the info lines at the top of the menu
    m_MoneyTextObj->m_Transform.translation = Ui::TextAt("menu", TEXT_LEFT_MARGIN + 100.0f, INFO_START_Y, m_MoneyText->GetSize());
    m_MoneyTextObj->SetVisible(m_HasMoney);
}

void StartMenu::SetPlayerInfo(int money) {
    m_MoneyText->SetText("Money: $" + std::to_string(money));
    BuildInfoDisplay();  // reposition them when shown
}

// -------------------------------------------------------------------
// Show / hide
// -------------------------------------------------------------------
void StartMenu::SetVisible(bool visible) {
    m_BoxUI->SetVisible(visible);
    for (auto& go : m_ItemTexts)   go->SetVisible(visible);
    for (auto& go : m_ItemSprites) go->SetVisible(visible);
    m_CursorUI->SetVisible(visible);
    m_MoneyTextObj->SetVisible(visible && m_HasMoney);

    if (visible) {
        m_CursorIndex = 0;
        UpdateCursorPosition();
    }
}

// -------------------------------------------------------------------
// Input handling
// -------------------------------------------------------------------
StartMenu::Option StartMenu::Update() {
    return ProcessInput();
}

StartMenu::Option StartMenu::ProcessInput() {
    if (m_InputTimer > 0) {
        --m_InputTimer;
        return Option::NONE;
    }

    if (GameInput::IsKeyDown(Util::Keycode::UP) || GameInput::IsKeyDown(Util::Keycode::W)) {
        m_CursorIndex = (m_CursorIndex - 1 + m_Items.size()) % m_Items.size();
        UpdateCursorPosition();
        m_InputTimer = INPUT_COOLDOWN;
    }
    else if (GameInput::IsKeyDown(Util::Keycode::DOWN) || GameInput::IsKeyDown(Util::Keycode::S)) {
        m_CursorIndex = (m_CursorIndex + 1) % m_Items.size();
        UpdateCursorPosition();
        m_InputTimer = INPUT_COOLDOWN;
    }

    if (GameInput::IsKeyDown(Util::Keycode::RETURN) || GameInput::IsKeyDown(Util::Keycode::Z)) {
        return m_Items[m_CursorIndex].value;
    }

    if (GameInput::IsKeyDown(Util::Keycode::ESCAPE) || GameInput::IsKeyDown(Util::Keycode::X)) {
        return Option::CANCEL;
    }

    return Option::NONE;
}

// -------------------------------------------------------------------
// Cursor movement
// -------------------------------------------------------------------
void StartMenu::UpdateCursorPosition() {
    if (m_CursorIndex < 0 || m_CursorIndex >= static_cast<int>(m_ItemTexts.size()))
        return;

    float textY = m_ItemTexts[m_CursorIndex]->m_Transform.translation.y;
    m_CursorUI->m_Transform.translation = {
        TEXT_LEFT_MARGIN + CURSOR_OFFSET_X,
        textY + 5.0f
    };
}

// -------------------------------------------------------------------
// Cleanup (if needed, e.g. when rebuilding)
// -------------------------------------------------------------------
void StartMenu::ClearAll() {
    for (auto& go : m_ItemTexts)   m_Renderer->RemoveChild(go);
    for (auto& go : m_ItemSprites) m_Renderer->RemoveChild(go);
    m_ItemTexts.clear();
    m_ItemSprites.clear();
}