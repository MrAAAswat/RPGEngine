#pragma once
#include "Util/GameObject.hpp"
#include "Util/Text.hpp"
#include "Util/Renderer.hpp"
#include <memory>
#include <vector>
#include <string>
#include <map>
#include "ShopList.hpp"

class ShopMenu {
public:
    enum class Result { NONE, BACK, BUY_ITEM, SELL_ITEM };

    explicit ShopMenu(std::shared_ptr<Util::Renderer> renderer);
    ~ShopMenu() = default;

    // Shows the page to buy from. `bag`: how many of each item the player has.
    void Open(const std::vector<ShopItem>& stock, const std::map<std::string, int>& bag, int money, const ShopList::Props& props);
    // After a sale: the same page with what there is now.
    void Refresh(const std::vector<ShopItem>& stock, const std::map<std::string, int>& bag, int money);
    void Hide();
    Result Update();                       // returns action
    std::string GetSelectedItemName() const;   // "" if the page lists nothing

private:
    void ShowList();      // the rows (or the line of an empty page), the cursor and the picture
    void UpdateCursorPosition();
    void UpdatePreviewImage();              // NEW
    void ClearItems();
    void SetPlayerMoney(int money);

    std::shared_ptr<Util::Renderer> m_Renderer;

    // --- UI Elements ---
    std::shared_ptr<Util::GameObject> m_BoxUI;
    std::vector<std::shared_ptr<Util::GameObject>> m_ItemTexts;
    std::vector<std::shared_ptr<Util::GameObject>> m_ItemSprites;
    std::shared_ptr<Util::GameObject> m_CursorUI;

    // Money display
    std::shared_ptr<Util::GameObject> m_MoneyTextObj;
    std::shared_ptr<Util::Text>       m_MoneyText;

    // Large preview icon (bottom‑left)
    std::shared_ptr<Util::GameObject> m_LargePreviewIcon;   // NEW

    // --- Data ---
    ShopList m_List;

    // Input cooldown
    int m_InputTimer = 0;
    static constexpr int INPUT_DELAY = 10;

    // Layout – calibrated to itemstorage_bg.PNG notepad area
    static constexpr float START_Y          = 242.0f;   // top slot
    static constexpr float LINE_SPACING     = 59.5f;
    static constexpr float TEXT_OFFSET_X    = -220.0f;  // left edge of notepad
    static constexpr float CURSOR_OFFSET_X  = -260.0f;  // to the left of text
    static constexpr float SPRITE_SCALE     = 2.0f;
    static constexpr float SPRITE_X_OFFSET  = -300.0f;  // small icon next to text
    static constexpr float MONEY_TEXT_X     = 300.0f;   // top‑right of screen
    static constexpr float MONEY_TEXT_Y     = 290.0f;
    static constexpr float PREVIEW_POS_X    = -388.0f;  // bottom‑left box
    static constexpr float PREVIEW_POS_Y    = -250.0f;
};
