#ifndef NPC_HPP
#define NPC_HPP

#include "Character.hpp"
#include "NpcRules.hpp"
#include "Player.hpp"          // for Player::SetLocked / StopMoving
#include "Item.hpp"
#include "ShopData.hpp"

#include <string>
#include <vector>
#include <utility>
#include <memory>              // for std::shared_ptr

// ============================================================
//  MovementType — how the NPC behaves between interactions
// ============================================================
enum class MovementType {
    STILL, LOOK_AROUND, WANDER, PATROL
};

// ============================================================
//  NPC
// ============================================================
// NPCs are owned by Map (shared_ptr) and destroyed when a level loads. Code
// that keeps one beyond the current frame holds a std::weak_ptr.
class NPC : public Character, public std::enable_shared_from_this<NPC> {
public:
    NPC(float x, float y, const std::string& spritePath, bool visible = true);

    // One step: walking, deciding, seeing the player. Not while the map is paused.
    glm::vec2 Update(std::shared_ptr<Map> map) override;
    // Whether it is there, its look, whether it is drawn and its depth: every step, paused
    // or not, so a flag set in a conversation shows while the box is open.
    void Refresh(const Map& map);

    // npcs.json id (also the NPC's events' "npc" field).
    void SetId(int id) { m_Id = id; }
    int GetId() const { return m_Id; }

    // Visibility, dialogue and the effects after talking (npcs.json), shared
    // with the map's NPC registry.
    void SetRules(std::shared_ptr<const NpcRules> rules) { m_Rules = std::move(rules); }

    // Turns to the player and locks; returns the lines to say now.
    NpcSpeech Interact(const Character& player, const Rules& rules, const GameContext& game);
    // The effects to run when the dialogue closes.
    const Effects& GetThen() const;
    void FaceToward(int playerGridX, int playerGridY);

    void SetLocked(bool locked) { m_Locked = locked; }
    bool IsLocked() const       { return m_Locked; }

    // Movement
    void SetMovementType(MovementType type) { m_MovementType = type; }
    void SetMoveInterval(float seconds)     { m_MoveInterval = seconds; }
    void SetWanderRadius(int radius)        { m_WanderRadius = radius; }
    void SetSpawnPoint(int x, int y)        { m_SpawnGridX = x; m_SpawnGridY = y; }
    void AddPatrolPoint(int gridX, int gridY) {
        m_PatrolPoints.emplace_back(gridX, gridY);
    }

    // Misc
    void SetDynamicZ(bool dynamic) { m_UseDynamicZ = dynamic; }

    // Set when the NPC spots the player and walks up, so it doesn't again.
    void SetInteractFlag(const std::string& flag) { m_InteractFlag = flag; }
    const std::string& GetInteractFlag() const { return m_InteractFlag; }

    // --- Sight & Chase ---
    // A walk-up that can't take a step for this long (game time) ends where it is.
    static constexpr float BLOCKED_MS = 2000.0f;
    void SetSight(int range, const std::string& facing);
    // The player stands in a cell they look over (Sight::Cells: nobody sees past what blocks).
    bool PlayerInSight(std::shared_ptr<Map> map);
    glm::vec2 ChasePlayer(std::shared_ptr<Map> map);
    void SetChaseTarget(int x, int y) { m_PlayerTargetX = x; m_PlayerTargetY = y; }

    // Shown and talkable: its visibleIf holds (updated every step by Refresh).
    bool IsActive() const { return m_Active; }
    void RefreshActive(const Map& map);
    void RefreshLook(const Map& map);   // npcs.json "looks"
    bool IsVisibleFromConfig() const { return m_IsVisibleFromConfig; }   // npcs.json "visible"
    void SetAlwaysVisible(bool visible) { m_IsVisibleFromConfig = visible; }

    // Drawn only while it is there (visibleIf and "visible") and near the screen (Map's
    // culling sets it every frame, ViewCull); off the screen it still walks and looks.
    void SetInView(bool inView) { m_InView = inView; ApplyVisibility(); }
    bool InView() const { return m_InView; }
    void ApplyVisibility() { SetVisible(m_Active && m_IsVisibleFromConfig && m_InView); }

protected:
    void LoadSprites() override;

    // Sight data
    bool      m_HasSight      = false;
    int       m_SightRange    = 3;
    std::string m_SightDirection = "Down";

    // Chase / trigger state
    bool m_Chasing       = false;
    bool m_Triggered     = false;
    int  m_PlayerTargetX = -1;
    int  m_PlayerTargetY = -1;
    float m_BlockedMs = 0.0f;   // since the last step of the walk-up

private:
    std::string m_SpritePath;   // what it is drawn as now
    std::string m_OwnSprite;    // npcs.json "texture"
    bool        m_IsVisibleFromConfig = true;
    int         m_Id = 0;
    std::shared_ptr<const NpcRules> m_Rules;
    bool        m_Active = true;
    bool        m_InView = true;   // until Map's first culling


    MovementType m_MovementType = MovementType::STILL;
    bool         m_Locked       = false;
    float        m_MoveTimer    = 0.0f;
    bool         m_Staggered    = false;   // its first step has been put off by a random time
    float        m_MoveInterval = 2.0f;

    int m_SpawnGridX = 0, m_SpawnGridY = 0;
    int m_WanderRadius = 3;

    std::vector<std::pair<int, int>> m_PatrolPoints;
    int  m_PatrolIndex   = 0;
    bool m_PatrolReverse = false;

    std::string m_InteractFlag;

    // Helpers
    void LoadDialogue(const std::string& path, std::vector<std::string>& out);
    std::vector<std::string> BuildWalkCycle(const std::string& baseFramePath) const;
    static bool FileExists(const std::string& path);
    void EndWalkUp(std::shared_ptr<Map> map);   // the player is free, and they speak from where they are
    bool TryMoveInDirection(int dx, int dy, std::shared_ptr<Map> map);
    void DoLookAround(RandomService& random);
    void DoWander(std::shared_ptr<Map> map);
    void DoPatrol(std::shared_ptr<Map> map);
};

#endif // NPC_HPP