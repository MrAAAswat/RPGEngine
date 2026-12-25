#pragma once
// Particles (phase 41): small squares that rise like smoke or drift like dust, made by emitters
// a map's props carry (props.json "particles": {"kind": "smoke"|"dust", "rate", "area",
// "color"}). Pure: stepped with the game's frame time and its own RandomService, seeded once from
// the game's (GameContext::Random), so a scripted run gives the same particles every time.
// Places are world units with Y up, as on a map at the game's starting camera; MapEffectsPass
// draws them where the camera shows them.
#include "RandomService.hpp"

#include <glm/vec2.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <vector>

struct ParticleSettings {
    enum class Kind { SMOKE, DUST };
    Kind kind = Kind::DUST;
    float rate = 4.0f;                      // new particles a second (0.1..60)
    float area = 0.0f;                      // cells around the emitter they start in (0..8); the kind's if left out
    float color[3] = {0.5f, 0.47f, 0.42f};  // the kind's if left out

    static ParticleSettings Parse(const nlohmann::json& j, const std::string& where, std::vector<std::string>& errors);
};

struct Particle {
    glm::vec2 at{0.0f, 0.0f}, velocity{0.0f, 0.0f};   // world units, per second
    float age = 0, life = 1;                           // ms
    float size = 4, grow = 0;                          // world units; grow: per second
    float alpha = 0.5f;                                // at its brightest
    float color[3] = {1, 1, 1};

    float Size() const { return size + grow * age / 1000.0f; }
    // Fades in over the first fifth of its life and out over the rest.
    float Alpha() const;
};

class ParticleSystem {
public:
    static constexpr size_t MAX_PER_EMITTER = 64;

    void Seed(uint32_t seed) { m_Random.Seed(seed); }
    void Clear();
    void AddEmitter(const ParticleSettings& settings, glm::vec2 at);
    // Moves every particle on by `ms`, takes away the ones whose life is over and lets each
    // emitter make the ones it owes (never more than MAX_PER_EMITTER alive).
    void Step(float ms);

    const std::vector<Particle>& Particles() const { return m_Particles; }
    size_t Emitters() const { return m_Emitters.size(); }

private:
    struct Emitter {
        ParticleSettings settings;
        glm::vec2 at;
        float owed = 0;   // particles, carried between steps
        size_t alive = 0;
    };
    void Spawn(size_t emitter);

    RandomService m_Random;
    std::vector<Emitter> m_Emitters;
    std::vector<Particle> m_Particles;
    std::vector<size_t> m_Owner;   // the emitter of each particle
};
