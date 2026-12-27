#ifndef CHARACTER_HPP
#define CHARACTER_HPP

#include "pch.hpp"
#include "MapObject.hpp"
#include "GameConfig.hpp"
#include "SpriteAnimation.hpp"
#include "Item.hpp" 
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

class Map;

struct InventoryData {
    int quantity;
    ItemCategory category = ItemCategory::GENERAL;
};

class Character : public MapObject {
public:
    // Drawn this frame: visible and with a picture (a wall has none). For Map::DrawnCounts.
    bool Shown() const { return m_Visible && m_Drawable != nullptr; }
    enum class Direction { DOWN, UP, LEFT, RIGHT };
    enum class State { IDLE, MOVING };
    
    Character(float x, float y);
    virtual ~Character() = default; 

    int GetGridX() const { return m_GridX; }
    int GetGridY() const { return m_GridY; }
    void SetGridPosition(int x, int y) { m_GridX = x; m_GridY = y; }
    
    bool IsMoving() const { return m_IsMoving; }
    void StopMoving();
    void SetBaseZIndex(float z) { m_BaseZIndex = z; }
    
    virtual glm::vec2 Update(std::shared_ptr<Map> map);
    // Depth follows the height on the screen: Map::Update sets it every step, paused or not.
    void UpdateDepth();
    void SetDirection(Direction dir);
    Direction GetFacingDirection() const { return m_Direction; }

    // --- INVENTORY SYSTEM ---
    void AddItem(const std::string& itemName, ItemCategory category, int amount = 1);
    bool RemoveItem(const std::string& itemName, int amount = 1);
    int GetItemCount(const std::string& itemName) const;
    void PrintInventory() const; 
    
    std::unordered_map<std::string, InventoryData> GetInventory() const { return m_Inventory; }
    void SetInventory(const std::unordered_map<std::string, InventoryData>& loadedInv) { m_Inventory = loadedInv; }

    int  GetMoney() const { return m_Money; }
    void SetMoney(const int money) {m_Money = money;} 
    
    void AddMoney(int amount) { m_Money += amount; }
    bool SpendMoney(int amount) {
        if (m_Money >= amount) {
            m_Money -= amount;
            return true;
        }
        return false;
    }
    void SnapToGrid();

protected:
    // The Backpack
    std::unordered_map<std::string, InventoryData> m_Inventory;
    
    virtual void LoadSprites() = 0; 
    //bool m_UseDynamicZ = true;
    bool m_UseDynamicZ = true;
    virtual void UpdateSprite();
    float m_BaseZIndex = 0.8f;
    float m_FootOffsetY = 0.0f;
    
    bool TryMove(int dx, int dy, std::shared_ptr<Map> map);

    bool m_IsMoving = false;                
    glm::vec2 m_CurrentDirection = {0, 0};  
    float m_PixelsMoved = 0.0f;             
    float m_Speed = 200.0f; 

    int m_GridX = 6;
    int m_GridY = 6;

    Direction m_Direction = Direction::DOWN;
    State m_State = State::IDLE;

    // Walk cycles, timed by the game's frame time: Update advances the one shown (phase 33).
    std::shared_ptr<SpriteAnimation> m_AnimDown;
    std::shared_ptr<SpriteAnimation> m_AnimUp;
    std::shared_ptr<SpriteAnimation> m_AnimLeft;
    std::shared_ptr<SpriteAnimation> m_AnimRight;
    std::shared_ptr<SpriteAnimation> m_CurrentAnimation;
    float m_SpeedMultiplier = 1.0f;
    
    int m_Money = 3000; 

};

#endif