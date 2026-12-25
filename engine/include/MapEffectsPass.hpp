#pragma once
// Particles and lights over the drawn map (phase 41), before the screens are drawn over it and
// before the colour grade. App::Draw calls Draw after MapRenderer. Particles are squares blended
// over the map; then, on a lit map (Lighting::For), the light map is drawn into a framebuffer of
// the virtual screen's size and multiplied over what is drawn. The light map is
// LightMaths::At at each pixel, as the map preview computes it. Needs GL; does nothing (and
// touches no GL) when the map has no particles and isn't lit.
#include "Lighting.hpp"

#include <cstddef>
#include <optional>
#include <vector>

class Map;

class MapEffectsPass {
public:
    MapEffectsPass() = default;
    ~MapEffectsPass();
    MapEffectsPass(const MapEffectsPass&) = delete;
    MapEffectsPass& operator=(const MapEffectsPass&) = delete;

    // `width` x `height`: the virtual screen, bound with its viewport at (0, 0).
    void Draw(const Map& map, const std::optional<Ambient>& ambient, int width, int height);

    // The last frame's: lights in the light map, particles drawn.
    std::size_t Lights() const { return m_Lights; }
    std::size_t ParticlesDrawn() const { return m_Particles; }
    std::size_t DrawCalls() const { return m_DrawCalls; }

private:
    bool Init();
    void DrawParticles(const Map& map, int width, int height);
    void DrawLights(const Ambient& ambient, const std::vector<LitPoint>& lights, int width, int height);

    bool m_Tried = false, m_Ready = false, m_FramebufferTried = false;
    unsigned int m_LightProgram = 0, m_MultiplyProgram = 0, m_ParticleProgram = 0;
    unsigned int m_Vao = 0, m_ParticleVao = 0, m_ParticleBuffer = 0;
    unsigned int m_Framebuffer = 0, m_LightTexture = 0;
    int m_TexWidth = 0, m_TexHeight = 0;
    std::vector<float> m_Vertices;
    std::size_t m_Lights = 0, m_Particles = 0, m_DrawCalls = 0;
};
