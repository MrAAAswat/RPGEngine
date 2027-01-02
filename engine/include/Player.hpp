#ifndef PLAYER_HPP
#define PLAYER_HPP
#include "Character.hpp"
#include "Item.hpp"

class Player : public Character {
public:
    // `offsetY`: how much higher than half a cell above their cell's middle they are drawn
    // (GameDefinition::PlayerOffsetY; npcs.json's visualOffsetY).
    explicit Player(float x, float y, float offsetY = -9.0f);
    glm::vec2 Update(std::shared_ptr<Map> map) override;    // We override the base update to add our input logic
    bool HasHitDoor()           const { return m_HitDoor; }
    void ClearDoorFlag()              { m_HitDoor = false; }
    void HandleInput(std::shared_ptr<Map> map);
    bool JustFinishedMoving()   const { return m_JustFinishedMoving; }
    void SetLocked(bool locked) { m_Locked = locked; }
    bool IsLocked() const { return m_Locked; }
    float GetVisualOffsetY() const { return m_VisualOffsetY; }
    void SnapToGrid();
    // Just come through a door: standing, facing `way`. A direction key held from before counts again
    // once it is let go, unless it is this way's: the player walks on into the room, never across it.
    void ComeIn(Direction way);
    void Stand();   // still, and drawn so (StopMoving leaves the picture of the walk)

protected:
    void LoadSprites() override; // Loads the Red character sprites

private:
    float m_VisualOffsetY;   // world units
    bool Asks(Direction way) const;   // its key is held, and counts
    bool m_Ignored[4] = {};   // by Direction: held since before a door
    void UpdateSprite() override;
    bool m_HitDoor                  = false;
    bool m_JustFinishedMoving       = false;
    bool m_IsRunning = false;
    bool m_Locked = false;
    
    bool m_Walking = false, m_LeftFoot = true;   // the walk cycle goes on; the foot the next one starts with
    std::shared_ptr<SpriteAnimation> m_AnimRunDown;
    std::shared_ptr<SpriteAnimation> m_AnimRunUp;
    std::shared_ptr<SpriteAnimation> m_AnimRunLeft;
    std::shared_ptr<SpriteAnimation> m_AnimRunRight;
};

#endif