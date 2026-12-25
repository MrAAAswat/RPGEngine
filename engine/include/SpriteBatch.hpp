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
//
// The map's ground (phase 37) has a buffer of its own, made once a map (SetGround) and drawn
// by a second shader: each tile's matrix but for its place, which it reads from its column's
// and row's place now (SetPlaces, every frame: MapGroundMesh says why), the same floats a
// matrix of its own had, so the same pixels.
#include "MapDrawList.hpp"
#include "TextureAtlas.hpp"

#include <glm/mat4x4.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// A ground tile in the ground's buffer: its model matrix as MapDrawList::Model makes it, but
// for its place; its picture's spot; its column, its row, and 1 if it shows the water's frame.
struct GroundInstance {
    float model[16];
    std::int32_t spot[4];
    std::int32_t cell[4];
};

// What the ground draws this frame: its page, the part of the buffer each group draws
// ([first, end), MapGroundMesh::ShownRange), and the water animation's frame now.
struct GroundFrame {
    int page = -1;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    TextureAtlas::Spot water;
};

class SpriteBatch {
public:
    SpriteBatch() = default;
    ~SpriteBatch();
    SpriteBatch(const SpriteBatch&) = delete;
    SpriteBatch& operator=(const SpriteBatch&) = delete;

    // Where the picture read from `path` is on a page, putting it there the first time ("":
    // on none).
    TextureAtlas::Spot SpotOf(const std::string& path);
    // The ground's buffer, in its draw order, for a map of so many columns and rows of tiles
    // (false: the batch can't draw, so the tiles are drawn as sprites).
    bool SetGround(const std::vector<GroundInstance>& instances, std::size_t columns, std::size_t rows);
    // Where the ground's columns and rows are on the screen now (MapGroundMesh).
    void SetPlaces(const std::vector<float>& columns, const std::vector<float>& rows);
    // Draws `sprites` by `runs`; a run on no page is drawn by `drawAlone`, a ground run from the
    // ground's buffer by `ground`. Keeps the GL state PTSD draws with.
    void Draw(const std::vector<BatchSprite>& sprites, const std::vector<DrawRun>& runs, const glm::mat4& viewProjection,
              const std::function<void(const BatchSprite&)>& drawAlone, const GroundFrame* ground = nullptr);
    std::size_t DrawCalls() const { return m_DrawCalls; }   // the last Draw's
    int Pages() const { return static_cast<int>(m_Pages.size()); }

private:
    bool Init();
    TextureAtlas::Spot Put(const std::string& path);
    void BindMine();
    void DrawGround(const DrawRun& run, const std::vector<BatchSprite>& sprites, const GroundFrame& ground,
                    const glm::mat4& viewProjection);

    bool m_Tried = false, m_Ready = false;
    unsigned int m_Program = 0, m_Vao = 0, m_Corners = 0, m_Indices = 0, m_Instances = 0;
    int m_ViewProjection = -1;
    // The ground's: its program, buffer (and its VAO), and its columns' and rows' places.
    unsigned int m_GroundProgram = 0, m_GroundVao = 0, m_GroundInstances = 0, m_Places = 0, m_PlacesTexture = 0;
    int m_GroundViewProjection = -1, m_GroundFirstRow = -1, m_GroundWater = -1;
    std::size_t m_GroundSize = 0, m_GroundColumns = 0, m_GroundRows = 0;
    int m_PageSize = TextureAtlas::PAGE_SIZE;
    std::vector<unsigned int> m_Pages;             // GL textures
    std::vector<TextureAtlas::Shelves> m_Shelves;  // one per page
    std::unordered_map<std::string, TextureAtlas::Spot> m_Spots;   // by file
    std::size_t m_DrawCalls = 0;
};
