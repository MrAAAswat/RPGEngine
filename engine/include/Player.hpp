#ifndef PLAYER_HPP
#define PLAYER_HPP
#include "Character.hpp"
#include "Item.hpp"

class Player : public Character {
public:
    Player(float x, float y);
    glm::vec2 Update(std::shared_ptr<Map> map) override;    // We override the base update to add our input logic
    bool HasHitDoor()           const { return m_HitDoor; }
    void ClearDoorFlag()              { m_HitDoor = false; }
    void HandleInput(std::shared_ptr<Map> map);
    bool JustFinishedMoving()   const { return m_JustFinishedMoving; }
    void SetLocked(bool locked) { m_Locked = locked; }
    bool IsLocked() const { return m_Locked; }
    float GetVisualOffsetY() const { return m_VisualOffsetY; }
    void SnapToGrid();
    void Stand();   // still, and drawn so (StopMoving leaves the picture of the walk)

protected:
    void LoadSprites() override; // Loads the Red character sprites

private:
    float m_VisualOffsetY = -12.0f;
    void UpdateSprite() override;
    bool m_HitDoor                  = false;
    bool m_JustFinishedMoving       = false;
    bool m_IsRunning = false;
    bool m_Locked = false;
    
    std::shared_ptr<SpriteAnimation> m_AnimRunDown;
    std::shared_ptr<SpriteAnimation> m_AnimRunUp;
    std::shared_ptr<SpriteAnimation> m_AnimRunLeft;
    std::shared_ptr<SpriteAnimation> m_AnimRunRight;
};

#endif