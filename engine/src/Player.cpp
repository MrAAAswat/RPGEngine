#include "Player.hpp"
#include "GameInput.hpp"
#include "ResourcePaths.hpp"
#include "GameConfig.hpp"
#include "Util/Keycode.hpp"
#include "Map.hpp"

namespace {
bool Held(Character::Direction way) {
    using Util::Keycode;
    switch (way) {
        case Character::Direction::UP:    return GameInput::IsKeyPressed(Keycode::W) || GameInput::IsKeyPressed(Keycode::UP);
        case Character::Direction::DOWN:  return GameInput::IsKeyPressed(Keycode::S) || GameInput::IsKeyPressed(Keycode::DOWN);
        case Character::Direction::LEFT:  return GameInput::IsKeyPressed(Keycode::A) || GameInput::IsKeyPressed(Keycode::LEFT);
        case Character::Direction::RIGHT: return GameInput::IsKeyPressed(Keycode::D) || GameInput::IsKeyPressed(Keycode::RIGHT);
    }
    return false;
}
constexpr Character::Direction WAYS[] = {Character::Direction::DOWN, Character::Direction::UP, Character::Direction::LEFT,
                                         Character::Direction::RIGHT};
}  // namespace

bool Player::Asks(Direction way) const { return !m_Ignored[static_cast<int>(way)] && Held(way); }

void Player::ComeIn(Direction way) {
    for (const Direction other : WAYS) m_Ignored[static_cast<int>(other)] = other != way && Held(other);
    SetDirection(way);
    Stand();
}

Player::Player(float x, float y, float offsetY)
    : Character(x, y), m_VisualOffsetY(offsetY * GameConfig::SCALE / 3.0f) {
    // 1. Load our specific Red sprites
    m_BaseZIndex = 0.8f;
    LoadSprites();
    //m_FootOffsetY += 8.0f;
    m_Transform.translation.y += m_VisualOffsetY;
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
    m_AnimRunDown  = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(RundownFrames),  80);
    m_AnimRunUp    = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(RunupFrames),    80);
    m_AnimRunLeft  = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(RunleftFrames),  80);
    m_AnimRunRight = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(RunrightFrames), 80);

    m_AnimDown  = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(downFrames),  150);
    m_AnimUp    = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(upFrames),    150);
    m_AnimLeft  = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(leftFrames),  150);
    m_AnimRight = std::make_shared<SpriteAnimation>(ResourcePaths::Fallback(rightFrames), 150);

    m_CurrentAnimation = m_AnimDown;
    m_Drawable = m_CurrentAnimation;
}

void Player::HandleInput(std::shared_ptr<Map> map) {
    if (IsMoving()) return;

    // Read shift state before anything else
    m_IsRunning = GameInput::IsKeyPressed(Util::Keycode::LSHIFT) ||
                  GameInput::IsKeyPressed(Util::Keycode::RSHIFT);

    int dx = 0, dy = 0;

    if      (Asks(Direction::UP))    { dy = -1; m_Direction = Direction::UP; }
    else if (Asks(Direction::DOWN))  { dy =  1; m_Direction = Direction::DOWN; }
    else if (Asks(Direction::LEFT))  { dx = -1; m_Direction = Direction::LEFT; }
    else if (Asks(Direction::RIGHT)) { dx =  1; m_Direction = Direction::RIGHT; }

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
    for (const Direction way : WAYS)
        if (!Held(way)) m_Ignored[static_cast<int>(way)] = false;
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
        // Off with a stride, not with the picture of standing (a short step would only glide), the other foot each time.
        if (!m_Walking) {
            m_CurrentAnimation->SetCurrentFrame(m_LeftFoot ? 1 : 3);
            m_LeftFoot = !m_LeftFoot;
        }
        m_Walking = true;
        m_CurrentAnimation->Play();
    } else {
        m_Walking = false;
        m_CurrentAnimation->Pause();
        m_CurrentAnimation->SetCurrentFrame(0);
    }
}

void Player::Stand() {
    StopMoving();
    m_IsRunning = false;
    UpdateSprite();
}

void Player::SnapToGrid() {
    float worldX = GameConfig::CAMERA_START_X + (m_GridX * GameConfig::EFFECTIVE_TILE_SIZE);
    float worldY = GameConfig::CAMERA_START_Y - (m_GridY * GameConfig::EFFECTIVE_TILE_SIZE) + m_VisualOffsetY;
    m_Transform.translation = { worldX, worldY };
}