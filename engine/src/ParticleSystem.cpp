#include "ParticleSystem.hpp"

#include "GameConfig.hpp"

#include <algorithm>
#include <cmath>

using json = nlohmann::json;

namespace {
// What each kind looks like when props.json says nothing more.
struct KindLook {
    float area, color[3];
};
KindLook LookOf(ParticleSettings::Kind kind) {
    if (kind == ParticleSettings::Kind::SMOKE) return {0.2f, {0.55f, 0.55f, 0.55f}};
    return {1.5f, {0.5f, 0.47f, 0.42f}};   // grey specks, seen where a light falls
}
}  // namespace

ParticleSettings ParticleSettings::Parse(const json& j, const std::string& where, std::vector<std::string>& errors) {
    ParticleSettings s;
    if (!j.is_object()) {
        errors.push_back(where + ": expected {\"kind\": \"smoke\" or \"dust\", \"rate\", \"area\", \"color\"}, got " + j.dump());
        return s;
    }
    static const std::vector<std::string> known = {"kind", "rate", "area", "color"};
    for (const auto& [key, value] : j.items())
        if (std::find(known.begin(), known.end(), key) == known.end())
            errors.push_back(where + ": unknown field \"" + key + "\" (kind, rate, area, color)");
    const json kind = j.value("kind", json());
    if (kind == "smoke") s.kind = Kind::SMOKE;
    else if (kind == "dust") s.kind = Kind::DUST;
    else errors.push_back(where + ".kind: expected \"smoke\" or \"dust\", got " + kind.dump());
    const KindLook look = LookOf(s.kind);
    s.area = look.area;
    std::copy(look.color, look.color + 3, s.color);

    auto number = [&](const char* key, double lo, double hi, float& out) {
        if (!j.contains(key)) return;
        const json& v = j[key];
        if (!v.is_number() || v.get<double>() < lo || v.get<double>() > hi) {
            errors.push_back(where + "." + key + ": expected a number from " + json(lo).dump() + " to " +
                             json(hi).dump() + ", got " + v.dump());
            return;
        }
        out = v.get<float>();
    };
    number("rate", 0.1, 60.0, s.rate);
    number("area", 0.0, 8.0, s.area);
    if (j.contains("color")) {
        const json& t = j["color"];
        bool ok = t.is_array() && t.size() == 3;
        for (size_t i = 0; ok && i < 3; ++i) ok = t[i].is_number() && t[i].get<double>() >= 0 && t[i].get<double>() <= 1;
        if (!ok) errors.push_back(where + ".color: expected [r, g, b] with each from 0 to 1, got " + t.dump());
        else for (int i = 0; i < 3; ++i) s.color[i] = t[i].get<float>();
    }
    return s;
}

float Particle::Alpha() const {
    const float t = std::clamp(age / life, 0.0f, 1.0f);
    const float in = std::min(t / 0.2f, 1.0f), out = t < 0.2f ? 1.0f : 1.0f - (t - 0.2f) / 0.8f;
    return alpha * std::min(in, out);
}

void ParticleSystem::Clear() {
    m_Emitters.clear();
    m_Particles.clear();
    m_Owner.clear();
}

void ParticleSystem::AddEmitter(const ParticleSettings& settings, glm::vec2 at) {
    m_Emitters.push_back({settings, at, 0.0f, 0});
}

void ParticleSystem::Spawn(size_t index) {
    Emitter& e = m_Emitters[index];
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE;
    // Random numbers are drawn in one fixed order, so the same seed gives the same particles.
    const float angle = m_Random.Unit() * 6.2831853f, distance = std::sqrt(m_Random.Unit()) * e.settings.area * cell;
    const float a = m_Random.Unit(), b = m_Random.Unit(), c = m_Random.Unit();
    Particle p;
    p.at = e.at + glm::vec2(std::cos(angle), std::sin(angle)) * distance;
    std::copy(e.settings.color, e.settings.color + 3, p.color);
    if (e.settings.kind == ParticleSettings::Kind::SMOKE) {
        p.velocity = {(a - 0.5f) * 16.0f, 28.0f + b * 16.0f};
        p.life = 2200.0f + c * 800.0f;
        p.size = 6.0f;
        p.grow = 7.0f;
        p.alpha = 0.45f;
    } else {
        p.velocity = {(a - 0.5f) * 14.0f, (b - 0.5f) * 10.0f};
        p.life = 3000.0f + c * 2000.0f;
        p.size = 4.0f;
        p.grow = 0.0f;
        p.alpha = 0.8f;
    }
    m_Particles.push_back(p);
    m_Owner.push_back(index);
    ++e.alive;
}

void ParticleSystem::Step(float ms) {
    if (ms <= 0.0f) return;
    const float seconds = ms / 1000.0f;
    size_t kept = 0;
    for (size_t i = 0; i < m_Particles.size(); ++i) {
        Particle p = m_Particles[i];
        p.age += ms;
        if (p.age >= p.life) {
            --m_Emitters[m_Owner[i]].alive;
            continue;
        }
        p.at += p.velocity * seconds;
        m_Particles[kept] = p;
        m_Owner[kept] = m_Owner[i];
        ++kept;
    }
    m_Particles.resize(kept);
    m_Owner.resize(kept);
    for (size_t i = 0; i < m_Emitters.size(); ++i) {
        Emitter& e = m_Emitters[i];
        e.owed += e.settings.rate * seconds;
        while (e.owed >= 1.0f) {
            e.owed -= 1.0f;
            if (e.alive < MAX_PER_EMITTER) Spawn(i);
        }
    }
}
