#include "Player.hpp"
#include "GameInput.hpp"
#include "ResourcePaths.hpp"
#include "GameConfig.hpp"
#include "Util/Keycode.hpp"
#include "Map.hpp"

Player::Player(float x, float y) : Character(x, y) {
    // 1. Load our specific Red sprites
    m_BaseZIndex = 0.8f;
    LoadSprites();
    //m_FootOffsetY += 8.0f;
    m_Transform.translation.y -= 12.0f;
    // 2. Snap to the first frame
    UpdateSprite(); 
    
}

void Player::LoadSprites() {
    const std::string CHAR_DIR = ResourcePaths::Root() + "/player/";

    std::vector<std::string> downFrames  = {
        CHAR_DIR + "character_000.png",
        CHAR_DIR + "character_001.png",
        CHAR_DIR + "character_000.png",
        CHAR_DIR + "character_002.png"
    };

    std::vector<std::string> upFrames = {
        CHAR_DIR + "character_003.png",
        CHAR_DIR + "character_004.png",
        CHAR_DIR + "character_003.png",
        CHAR_DIR + "character_005.png"
    };

    std::vector<std::string> leftFrames = {
        CHAR_DIR + "character_006.png",
        CHAR_DIR + "character_007.png",
        CHAR_DIR + "character_006.png",
        CHAR_DIR + "character_008.png"
    };

    std::vector<std::string> rightFrames = {
        CHAR_DIR + "character_009.png",
        CHAR_DIR + "character_010.png",
        CHAR_DIR + "character_009.png",
        CHAR_DIR + "character_011.png"
    };

        std::vector<std::string> RundownFrames  = {
        CHAR_DIR + "run1.png",
        CHAR_DIR + "run2.png",
        CHAR_DIR + "run1.png",
        CHAR_DIR + "run3.png"
    };

    std::vector<std::string> RunupFrames = {
        CHAR_DIR + "run4.png",
        CHAR_DIR + "run5.png",
        CHAR_DIR + "run4.png",
        CHAR_DIR + "run6.png"
    };

    std::vector<std::string> RunleftFrames = {
        CHAR_DIR + "run7.png",
        CHAR_DIR + "run8.png",
        CHAR_DIR + "run7.png",
        CHAR_DIR + "run9.png"
    };

    std::vector<std::string> RunrightFrames = {
        CHAR_DIR + "run10.png",
        CHAR_DIR + "run11.png",
        CHAR_DIR + "run10.png",
        CHAR_DIR + "run12.png"
    };

        // Fast version of walk anims (80ms vs 150ms = noticeably snappier)
    m_AnimRunDown  = std::make_shared<Util::Animation>(ResourcePaths::Fallback(RundownFrames),  false, 80, true, 0);
    m_AnimRunUp    = std::make_shared<Util::Animation>(ResourcePaths::Fallback(RunupFrames),    false, 80, true, 0);
    m_AnimRunLeft  = std::make_shared<Util::Animation>(ResourcePaths::Fallback(RunleftFrames),  false, 80, true, 0);
    m_AnimRunRight = std::make_shared<Util::Animation>(ResourcePaths::Fallback(RunrightFrames), false, 80, true, 0);

    m_AnimDown  = std::make_shared<Util::Animation>(ResourcePaths::Fallback(downFrames), false, 150, true, 0);
    m_AnimUp    = std::make_shared<Util::Animation>(ResourcePaths::Fallback(upFrames), false, 150, true, 0);
    m_AnimLeft  = std::make_shared<Util::Animation>(ResourcePaths::Fallback(leftFrames), false, 150, true, 0);
    m_AnimRight = std::make_shared<Util::Animation>(ResourcePaths::Fallback(rightFrames), false, 150, true, 0);

    m_CurrentAnimation = m_AnimDown;
    m_Drawable = m_CurrentAnimation;
}

void Player::HandleInput(std::shared_ptr<Map> map) {
    if (IsMoving()) return;

    // Read shift state before anything else
    m_IsRunning = GameInput::IsKeyPressed(Util::Keycode::LSHIFT) ||
                  GameInput::IsKeyPressed(Util::Keycode::RSHIFT);

    int dx = 0, dy = 0;

    if      (GameInput::IsKeyPressed(Util::Keycode::W)   || GameInput::IsKeyPressed(Util::Keycode::UP))    { dy = -1; m_Direction = Direction::UP; }
    else if (GameInput::IsKeyPressed(Util::Keycode::S)   || GameInput::IsKeyPressed(Util::Keycode::DOWN))  { dy =  1; m_Direction = Direction::DOWN; }
    else if (GameInput::IsKeyPressed(Util::Keycode::A)   || GameInput::IsKeyPressed(Util::Keycode::LEFT))  { dx = -1; m_Direction = Direction::LEFT; }
    else if (GameInput::IsKeyPressed(Util::Keycode::D)   || GameInput::IsKeyPressed(Util::Keycode::RIGHT)) { dx =  1; m_Direction = Direction::RIGHT; }

    if (dx != 0 || dy != 0) {
        int targetX = m_GridX + dx;
        int targetY = m_GridY + dy;

        int Prop = map->GetPropType(targetX, targetY);
        if (!map->IsWalkable(targetX, targetY) && Prop == GameConfig::PROP_INVISIBLE_DOOR) {
            m_HitDoor = true;
        }

        m_SpeedMultiplier = m_IsRunning ? 2.0f : 1.0f;  // <-- speed injected here
        m_CurrentDirection = {dx, dy};
        TryMove(dx, dy, map);
        if (!m_IsMoving) {
            m_State = State::IDLE;
            m_IsRunning = false;
        }
    } else {
        m_State    = State::IDLE;
        m_IsRunning = false;
    }
}

glm::vec2 Player::Update(std::shared_ptr<Map> map) {
    if (m_Locked) {
        if (m_IsMoving) {
            bool wasMoving = m_IsMoving;
            glm::vec2 movement = Character::Update(map);
            m_State = State::IDLE;
            //m_Transform.translation += movement;
            // If we just finished the step, update the NPC target
            if (wasMoving && !m_IsMoving) {
                map->UpdateApproachTarget();
            }
            UpdateSprite();
            return movement;
        }
        m_IsRunning = false;
        UpdateSprite();
        return glm::vec2(0.0f, 0.0f);
    }
    HandleInput(map);
    
    glm::vec2 movement = Character::Update(map);
    map->UpdateSteppedProps(m_GridX, m_GridY);
    return movement;
}

void Player::UpdateSprite() {
    // Pick run or walk set based on shift state
    auto& animDown  = m_IsRunning ? m_AnimRunDown  : m_AnimDown;
    auto& animUp    = m_IsRunning ? m_AnimRunUp    : m_AnimUp;
    auto& animLeft  = m_IsRunning ? m_AnimRunLeft  : m_AnimLeft;
    auto& animRight = m_IsRunning ? m_AnimRunRight : m_AnimRight;

    switch (m_Direction) {
        case Direction::DOWN:  m_CurrentAnimation = animDown;  break;
        case Direction::UP:    m_CurrentAnimation = animUp;    break;
        case Direction::LEFT:  m_CurrentAnimation = animLeft;  break;
        case Direction::RIGHT: m_CurrentAnimation = animRight; break;
    }
    m_Drawable = m_CurrentAnimation;

    // Preserve the exact play/pause logic from the base class
    if (m_State == State::MOVING) {
        m_CurrentAnimation->Play();
    } else {
        m_CurrentAnimation->Pause();
        m_CurrentAnimation->SetCurrentFrame(0);
    }
}
void Player::SnapToGrid() {
    float worldX = GameConfig::CAMERA_START_X + (m_GridX * GameConfig::EFFECTIVE_TILE_SIZE);
    float worldY = GameConfig::CAMERA_START_Y - (m_GridY * GameConfig::EFFECTIVE_TILE_SIZE) + m_VisualOffsetY;
    m_Transform.translation = { worldX, worldY };
}