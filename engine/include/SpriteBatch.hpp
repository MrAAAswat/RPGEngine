#pragma once
// Draws the map's sprites (MapDrawList) from atlas pages, one instanced draw call per run
// (phase 36). Needs a GL context, made the first time it is used; one shader written here as
// ColorGradePass's is, so packaging doesn't change.
//
// The shader repeats PTSD's Base.vert maths (viewProjection * model * corner, the corner's
// uv) and reads the texel TextureAtlas::TexelAt names, with texelFetch, from the picture's
// corner on its page: the pixels PTSD's own textures give. A picture goes on a page the
// first time it is drawn, its pixels read again from its file as PTSD read them (a missing
// file is PTSD's missing-texture picture); one too big for a page is named in the log once
// and drawn on its own, as one that isn't an image file PTSD knows.
#include "MapDrawList.hpp"
#include "TextureAtlas.hpp"

#include <glm/mat4x4.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

class SpriteBatch {
public:
    SpriteBatch() = default;
    ~SpriteBatch();
    SpriteBatch(const SpriteBatch&) = delete;
    SpriteBatch& operator=(const SpriteBatch&) = delete;

    // Where the picture read from `path` is on a page, putting it there the first time ("":
    // on none).
    TextureAtlas::Spot SpotOf(const std::string& path);
    // Draws `sprites` by `runs`; a run on no page is drawn by `drawAlone`. Keeps the GL state
    // PTSD draws with.
    void Draw(const std::vector<BatchSprite>& sprites, const std::vector<DrawRun>& runs, const glm::mat4& viewProjection,
              const std::function<void(const BatchSprite&)>& drawAlone);
    std::size_t DrawCalls() const { return m_DrawCalls; }   // the last Draw's
    int Pages() const { return static_cast<int>(m_Pages.size()); }

private:
    bool Init();
    TextureAtlas::Spot Put(const std::string& path);
    void BindMine();

    bool m_Tried = false, m_Ready = false;
    unsigned int m_Program = 0, m_Vao = 0, m_Corners = 0, m_Indices = 0, m_Instances = 0;
    int m_ViewProjection = -1;
    int m_PageSize = TextureAtlas::PAGE_SIZE;
    std::vector<unsigned int> m_Pages;             // GL textures
    std::vector<TextureAtlas::Shelves> m_Shelves;  // one per page
    std::unordered_map<std::string, TextureAtlas::Spot> m_Spots;   // by file
    std::size_t m_DrawCalls = 0;
};
