#include "ShopMenu.hpp"
#include "GameInput.hpp"
#include "ResourcePaths.hpp"
#include "UiWidgets.hpp"
#include "ResourceManager.hpp"
#include "Util/Keycode.hpp"

ShopMenu::ShopMenu(std::shared_ptr<Util::Renderer> renderer)
    : m_Renderer(renderer)
{
    // ── Full‑screen background (same as inventory) ──────────────────────
    m_BoxUI = std::make_shared<Util::GameObject>();
    auto boxImg = ResourceManager::GetImageStore().Get(ResourcePath("/UI/itemstorage_bg.png"));
    m_BoxUI->SetDrawable(boxImg);
    m_BoxUI->SetZIndex(90.0f);
    m_BoxUI->m_Transform.translation = {0.0f, 0.0f};
    m_BoxUI->m_Transform.scale = {1.0f, 1.0f};
    m_BoxUI->SetVisible(false);
    m_Renderer->AddChild(m_BoxUI);

    // ── Cursor ───────────────────────────────────────────────────────────
    m_CursorUI = std::make_shared<Util::GameObject>();
    auto cursorImg = ResourceManager::GetImageStore().Get(ResourcePath("/UI/Cursor.png"));
    m_CursorUI->SetDrawable(cursorImg);
    m_CursorUI->SetZIndex(92.0f);
    m_CursorUI->SetVisible(false);
    m_Renderer->AddChild(m_CursorUI);

    // ── Money display ────────────────────────────────────────────────────
    m_MoneyText = std::make_shared<Util::Text>(
        ResourcePaths::Font("text"), 30,
        "Money: $0", Util::Color(50, 50, 50));
    m_MoneyTextObj = std::make_shared<Util::GameObject>();
    m_MoneyTextObj->SetDrawable(m_MoneyText);
    m_MoneyTextObj->SetZIndex(93.0f);
    m_MoneyTextObj->SetVisible(false);
    m_MoneyTextObj->m_Transform.translation = {MONEY_TEXT_X, MONEY_TEXT_Y};
    m_Renderer->AddChild(m_MoneyTextObj);

    // ── Large preview icon (bottom‑left) ─────────────────────────────────
    m_LargePreviewIcon = std::make_shared<Util::GameObject>();
    m_LargePreviewIcon->SetZIndex(93.0f);
    m_LargePreviewIcon->m_Transform.scale = {3.0f, 3.0f};   // same upscale as inventory
    m_LargePreviewIcon->m_Transform.translation = {PREVIEW_POS_X, PREVIEW_POS_Y};
    m_LargePreviewIcon->SetVisible(false);
    m_Renderer->AddChild(m_LargePreviewIcon);
}

// -------------------------------------------------------------------
// Open / Refresh / Hide
// -------------------------------------------------------------------
void ShopMenu::Open(const std::vector<ShopItem>& stock, const std::map<std::string, int>& bag, int money,
                    const ShopList::Props& props) {
    m_List.Open(stock, bag, props);
    m_InputTimer = 0;
    SetPlayerMoney(money);
    m_BoxUI->SetVisible(true);
    m_MoneyTextObj->SetVisible(true);
    ShowList();
}

void ShopMenu::Refresh(const std::vector<ShopItem>& stock, const std::map<std::string, int>& bag, int money) {
    m_List.Update(stock, bag);
    SetPlayerMoney(money);
    ShowList();
}

void ShopMenu::Hide() {
    m_BoxUI->SetVisible(false);
    m_CursorUI->SetVisible(false);
    m_MoneyTextObj->SetVisible(false);
    m_LargePreviewIcon->SetVisible(false);
    ClearItems();
}

std::string ShopMenu::GetSelectedItemName() const {
    const int picked = m_List.Picked();
    return picked < 0 ? "" : m_List.Rows()[static_cast<size_t>(picked)].item;
}

// -------------------------------------------------------------------
// Rebuild the list (sprites + text) inside notepad area
// -------------------------------------------------------------------
void ShopMenu::ShowList() {
    ClearItems();

    std::vector<std::string> lines;
    for (const auto& row : m_List.Rows()) lines.push_back(row.text);
    if (lines.empty()) lines.push_back(m_List.Empty());
    for (size_t i = 0; i < lines.size(); ++i) {
        float y = START_Y - static_cast<float>(i) * LINE_SPACING;

        // Text only
        auto txt = std::make_shared<Util::Text>(
            ResourcePaths::Font("text"), 22,
            lines[i], Util::Color(70, 70, 70));
        auto txtObj = std::make_shared<Util::GameObject>();
        txtObj->SetDrawable(txt);
        txtObj->SetZIndex(91.0f);
        float textW = txt->GetSize().x;
        txtObj->m_Transform.translation = Ui::TextAt("text", TEXT_OFFSET_X + textW / 2.0f, y, txt->GetSize());
        m_Renderer->AddChild(txtObj);
        m_ItemTexts.push_back(txtObj);
    }
    m_CursorUI->SetVisible(m_List.Picked() >= 0);
    UpdateCursorPosition();
}

// -------------------------------------------------------------------
// Cursor & preview image
// -------------------------------------------------------------------
void ShopMenu::UpdateCursorPosition() {
    if (m_List.Picked() >= 0) {
        float y = m_ItemTexts[static_cast<size_t>(m_List.Picked())]->m_Transform.translation.y;
        m_CursorUI->m_Transform.translation = {
            CURSOR_OFFSET_X,               // to the left of the small icon
            y + 5.0f
        };
    }
    UpdatePreviewImage();   // refresh the big preview
}

void ShopMenu::UpdatePreviewImage() {
    if (m_List.Picked() < 0) {
        m_LargePreviewIcon->SetVisible(false);
        return;
    }

    const std::string& path = m_List.Rows()[static_cast<size_t>(m_List.Picked())].picture;
    if (path.empty()) {
        m_LargePreviewIcon->SetVisible(false);
        return;
    }

    auto img = ResourceManager::GetImageStore().Get(path);
    if (img) {
        m_LargePreviewIcon->SetDrawable(img);
        m_LargePreviewIcon->SetVisible(true);
    } else {
        m_LargePreviewIcon->SetVisible(false);
    }
}

// -------------------------------------------------------------------
// Input handling (TAB toggle included)
// -------------------------------------------------------------------
ShopMenu::Result ShopMenu::Update() {
    // Toggle buy/sell with TAB (immediate)
    if (GameInput::IsKeyDown(Util::Keycode::TAB)) {
        m_List.Toggle();
        ShowList();
        m_InputTimer = INPUT_DELAY;
        return Result::NONE;
    }

    // Leaving works on every page, whatever it lists.
    if (GameInput::IsKeyDown(Util::Keycode::X) || GameInput::IsKeyDown(Util::Keycode::ESCAPE))
        return Result::BACK;

    // Cooldown
    if (m_InputTimer > 0) {
        --m_InputTimer;
        return Result::NONE;
    }

    if (m_List.Rows().empty()) return Result::NONE;

    int by = 0;
    if (GameInput::IsKeyDown(Util::Keycode::UP) || GameInput::IsKeyDown(Util::Keycode::W))
        by = -1;
    else if (GameInput::IsKeyDown(Util::Keycode::DOWN) || GameInput::IsKeyDown(Util::Keycode::S))
        by = 1;
    if (by != 0) {
        m_List.Move(by);
        UpdateCursorPosition();   // also updates preview
        m_InputTimer = INPUT_DELAY;
    }

    if (GameInput::IsKeyDown(Util::Keycode::Z) || GameInput::IsKeyDown(Util::Keycode::RETURN))
        return m_List.GetMode() == ShopList::Mode::BUY ? Result::BUY_ITEM : Result::SELL_ITEM;

    return Result::NONE;
}

// -------------------------------------------------------------------
// Cleanup
// -------------------------------------------------------------------
void ShopMenu::ClearItems() {
    for (auto& go : m_ItemTexts)
        m_Renderer->RemoveChild(go);
    m_ItemTexts.clear();
}
// -------------------------------------------------------------------
// Money display
// -------------------------------------------------------------------
void ShopMenu::SetPlayerMoney(int money) {
    m_MoneyText->SetText("Money: $" + std::to_string(money));
    m_MoneyTextObj->m_Transform.translation = Ui::TextAt("text", MONEY_TEXT_X, MONEY_TEXT_Y, m_MoneyText->GetSize());
}
