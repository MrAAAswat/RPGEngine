#pragma once
// Lights on a map (phase 41), as pure maths: the game's GL pass (MapEffectsPass) and the map
// preview (MapRender) both draw them from here, so the two pictures agree.
//
// display.json "lighting" says which maps are lit and how dark they are where no lamp shines:
//   { "lighting": { "mode": "on", "ambient": 0.35, "color": [0.7, 0.75, 1.0],
//                   "maps": { "Cellar": {}, "Cave": { "ambient": 0.2 } } } }
// "maps" left out: every map is lit. "mode": "off", or no "lighting": nothing changes at all.
// props.json gives a prop a light: "light": { "radius": 3, "color": [1, 0.85, 0.6],
// "intensity": 1, "flicker": 0.2, "at": [0, -1] } (radius and at in cells, at from the
// picture's middle with y down). The light map at a pixel is the ambient colour plus each
// light's colour times its falloff, at most 1; it multiplies the map's colours.
#include <glm/vec2.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

// The light where no lamp shines: a level times a colour.
struct Ambient {
    float level = 0.4f;
    float color[3] = {1.0f, 1.0f, 1.0f};
    bool operator==(const Ambient& o) const {
        return level == o.level && color[0] == o.color[0] && color[1] == o.color[1] && color[2] == o.color[2];
    }
    bool operator!=(const Ambient& o) const { return !(*this == o); }
};

struct Lighting {
    bool on = false;
    Ambient ambient;                       // for every lit map without its own
    bool everyMap = true;                  // no "maps": every map is lit
    std::map<std::string, Ambient> maps;   // the lit maps, each with its ambient

    // The "lighting" object; problems go to `errors` naming the field, which keeps its default.
    static Lighting Parse(const nlohmann::json& j, const std::string& where, std::vector<std::string>& errors);
    // From display.json's text (null or missing: no lighting).
    static Lighting FromDisplay(const nlohmann::json& display, std::vector<std::string>& errors);
    // Reads display.json; a missing file means no lighting.
    static Lighting Load(const std::string& path, std::vector<std::string>& errors);

    // The ambient light of a map, or nothing if the map isn't lit.
    std::optional<Ambient> For(const std::string& map) const;
};

// props.json "light".
struct LightSource {
    float radius = 3.0f;                       // cells
    float color[3] = {1.0f, 0.85f, 0.6f};
    float intensity = 1.0f;                    // 0..4: the light added at its middle
    float flicker = 0.0f;                      // 0..1: how much it dims at most, now and then
    float at[2] = {0.0f, 0.0f};                // cells from the picture's middle, y down

    static LightSource Parse(const nlohmann::json& j, const std::string& where, std::vector<std::string>& errors);
};

// A light where it shines now: world units (screen pixels), Y up; rgb = colour x intensity x flicker.
struct LitPoint {
    float x = 0, y = 0, radius = 1;
    float rgb[3] = {0, 0, 0};
};

namespace LightMaths {
constexpr int MAX_LIGHTS = 64;   // drawn at once by the GL pass; more are left out (the farthest)

// 1 at the middle, 0 at the radius and beyond: (1 - (d/r)^2)^2, smooth at both ends.
float Falloff(float distanceSquared, float radius);
// The multiplier flicker gives at a moment (ms of game time): 1 - flicker x a smooth noise
// from 0 to 1 that changes about every 120 ms; the same for the same seed on every platform.
float Flicker(float flicker, float timeMs, uint32_t seed);
// A light's own seed for its flicker, from the cell its prop is in (so two lamps don't flicker alike).
uint32_t SeedOf(int x, int y);
// A light of a prop whose picture's middle is at `middle` (world units, Y up), at a moment.
LitPoint Place(const LightSource& light, glm::vec2 middle, float timeMs, uint32_t seed);
// The light map at a point: the ambient plus each light, each channel at most 1.
void At(const Ambient& ambient, const std::vector<LitPoint>& lights, float x, float y, float out[3]);
// A colour channel (0..255) times a light level, rounded, as the GL pass does.
int Multiply(int channel, float light);
}  // namespace LightMaths
