// MapPreview's drawing: a Scene as an image, its legend, and the id palette.
#include "GameConfig.hpp"
#include "MapPreview.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>
#include <unordered_map>

namespace MapPreview {
namespace {

constexpr uint32_t OUTSIDE = 0xFF303030, NO_TILE = 0xFF000000, UNDRAWABLE = 0xFFFF00FF;
constexpr uint32_t GRID = 0x59000000, GRID_FIFTH = 0x99000000, BORDER = 0xFFC0C0C0;
constexpr uint32_t SOLID_TINT = 0x40FF0000, WALL_RED = 0xFFFF0000, DOOR_BLUE = 0xFF3080FF, OTHER_GRAY = 0xFFB0B0B0;
constexpr uint32_t ANCHOR_YELLOW = 0xFFFFD800, WARP_GREEN = 0xFF40FF80, NPC_CYAN = 0xFF40E0FF, SIGHT = 0x40FFFF40, ZONE_PINK = 0xFFFF80FF;
constexpr uint32_t NPC_TINT = 0x5040E0FF, WARP_RED = 0xFFFF5040;
constexpr uint32_t WHITE = 0xFFFFFFFF, SHADE = 0xB0000000, PALETTE_CELL = 0xFF585858;
constexpr int GUTTER = 12;   // for the coordinates, times the scale

int Round(float v) { return static_cast<int>(std::lround(v)); }
// Image pixels per world unit.
float PerUnit(int scale) { return static_cast<float>(scale) / GameConfig::SCALE; }
float Pitch(int scale) { return GameConfig::EFFECTIVE_TILE_SIZE * PerUnit(scale); }
int Scale(const RenderOptions& o) { return std::max(o.scale, 1); }

// A world rectangle in pixels, relative to the top-left corner of cell (0, 0).
PixelRect ToPixels(const WorldRect& r, int scale) {
    const glm::vec2 origin = MapLayout::CellCentre(0, 0);
    const float half = GameConfig::EFFECTIVE_TILE_SIZE / 2, k = PerUnit(scale);
    const float left = (r.cx - r.w / 2 - (origin.x - half)) * k;
    const float top = ((origin.y + half) - (r.cy + r.h / 2)) * k;
    return {Round(left), Round(top), std::max(Round(r.w * k), 1), std::max(Round(r.h * k), 1)};
}

// The world point (Y up) at the top-left corner of cell (0, 0)'s pixels.
glm::vec2 LightOrigin() {
    const glm::vec2 origin = MapLayout::CellCentre(0, 0);
    const float half = GameConfig::EFFECTIVE_TILE_SIZE / 2;
    return {origin.x - half, origin.y + half};
}

// Where cell (0, 0) is on the canvas, and the canvas size without the legend:
// the map and its gutter, grown to hold every sprite.
struct Canvas {
    int ox = 0, oy = 0, w = 1, h = 1;
};

int TextWidth(const std::string& s, int scale) { return s.empty() ? 0 : static_cast<int>(s.size()) * 4 * scale - scale; }

bool Overlap(const PixelRect& a, const PixelRect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// Cell (x, y) in pixels from the top-left corner of cell (0, 0).
PixelRect CellRect(int x, int y, int scale) {
    const float pitch = Pitch(scale);
    const int left = Round(x * pitch), top = Round(y * pitch);
    return {left, top, Round((x + 1) * pitch) - left, Round((y + 1) * pitch) - top};
}

// The warps' labels, from the top-left corner of cell (0, 0): each beside its
// cell, or as near as there is room without covering a warp, a door, an NPC or another label.
std::vector<WarpLabel> PlaceLabels(const Scene& s, const RenderOptions& o) {
    std::vector<WarpLabel> labels;
    if (o.plain || !o.warps) return labels;
    const int scale = Scale(o), height = 7 * scale, width = Round(s.w * Pitch(scale));
    std::vector<PixelRect> taken;
    for (const auto& m : s.markers)
        if (m.kind == Marker::WARP_FROM || m.kind == Marker::WARP_TO || m.kind == Marker::DOOR || m.kind == Marker::NPC_STANDS ||
            m.kind == Marker::NPC_SOMETIMES)
            taken.push_back(CellRect(m.x, m.y, scale));
    for (const auto& m : s.markers) {
        if (m.kind != Marker::WARP_FROM) continue;
        WarpLabel label{"> " + m.text, m.bad, m.x, m.y, {}};
        const PixelRect cell = CellRect(m.x, m.y, scale);
        const int w = TextWidth(label.text, scale) + 2 * scale;
        auto fits = [&](int x, int y) {
            if (y < 0) return false;
            label.rect = {std::max(std::min(x, width - w), 0), y, w, height};
            return std::none_of(taken.begin(), taken.end(), [&](const PixelRect& t) { return Overlap(t, label.rect); });
        };
        const int lefts[] = {cell.x + (cell.w - w) / 2, cell.x, cell.x + cell.w - w};
        bool placed = false;
        for (int step = 0; !placed; ++step)   // ends: there is always room below the map
            for (const int y : {cell.y - (height + scale) * (step + 1), cell.y + cell.h + scale + (height + scale) * step})
                for (const int x : lefts) placed = placed || fits(x, y);
        taken.push_back({label.rect.x - 1, label.rect.y - 1, label.rect.w + 2, label.rect.h + 2});
        labels.push_back(label);
    }
    return labels;
}

Canvas MeasureMap(const Scene& s, const RenderOptions& o) {
    const int scale = Scale(o), gutter = o.plain ? 0 : GUTTER * scale;
    int left = -gutter, top = -gutter, right = Round(s.w * Pitch(scale)), bottom = Round(s.h * Pitch(scale));
    for (const auto& sprite : s.sprites) {
        const PixelRect r = ToPixels(sprite.rect, scale);
        left = std::min(left, r.x);
        top = std::min(top, r.y);
        right = std::max(right, r.x + r.w);
        bottom = std::max(bottom, r.y + r.h);
    }
    for (const auto& label : PlaceLabels(s, o)) {
        right = std::max(right, label.rect.x + label.rect.w);
        bottom = std::max(bottom, label.rect.y + label.rect.h);
    }
    return {-left, -top, std::max(right - left, 1), std::max(bottom - top, 1)};
}

// Draws `src` into a w x h rectangle (nearest pixel).
void BlitTo(Rgba& dst, const Rgba& src, const PixelRect& r) {
    if (src.w <= 0 || src.h <= 0) return;
    if (r.w % src.w == 0 && r.h == r.w / src.w * src.h) return Raster::Blit(dst, src, r.x, r.y, r.w / src.w);
    Rgba fitted = Rgba::Blank(r.w, r.h);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x)
            fitted.px[static_cast<size_t>(y) * r.w + x] = src.At((2 * x + 1) * src.w / (2 * r.w), (2 * y + 1) * src.h / (2 * r.h));
    Raster::Blit(dst, fitted, r.x, r.y, 1);
}

// Art is drawn on a layer of its own, which is graded as a whole (as the game
// grades its finished frame) and then laid over the canvas. Images the game
// can't draw become magenta boxes, which the grade must not turn gray.
class ArtLayer {
public:
    ArtLayer(int w, int h, ImageSource& images) : m_Layer(Rgba::Blank(w, h)), m_Images(images) {}

    void Draw(const std::string& image, const PixelRect& r) {
        // Loaded once per layer: a map draws the same few tiles thousands of times,
        // and every Load asks the disk for the file's time.
        auto it = m_Art.find(image);
        if (it == m_Art.end()) {
            const LoadedImage& img = m_Images.Load(image);
            it = m_Art.emplace(image, img.ok && img.problem.empty() ? img.rgba : Rgba{}).first;
        }
        if (it->second.w > 0) BlitTo(m_Layer, it->second, r);
        else m_Undrawable.push_back(r);
    }

    // On a lit map, the light map multiplied in before the grade (LightMaths, as the game's
    // MapEffectsPass does over its frame). `c`: where cell (0, 0) is in this layer. Each pixel's
    // light depends only on where it is on the map, so a part comes out as in the whole picture.
    void Light(const Scene& s, const Canvas& c, int scale) {
        if (!s.lighting) return;
        const float k = PerUnit(scale);
        const glm::vec2 left = LightOrigin();
        std::vector<LitPoint> row;
        float light[3];
        for (int py = 0; py < m_Layer.h; ++py) {
            const float wy = left.y - (static_cast<float>(py - c.oy) + 0.5f) / k;
            row.clear();
            for (const auto& l : s.lights)
                if (std::fabs(wy - l.point.y) < l.point.radius) row.push_back(l.point);
            for (int px = 0; px < m_Layer.w; ++px) {
                uint32_t& p = m_Layer.px[static_cast<size_t>(py) * m_Layer.w + px];
                if ((p >> 24) == 0) continue;
                const float wx = left.x + (static_cast<float>(px - c.ox) + 0.5f) / k;
                LightMaths::At(*s.lighting, row, wx, wy, light);
                uint32_t out = p & 0xFF000000u;
                const int shifts[3] = {16, 8, 0};
                for (int i = 0; i < 3; ++i)
                    out |= static_cast<uint32_t>(LightMaths::Multiply(static_cast<int>((p >> shifts[i]) & 0xFF), light[i]))
                           << shifts[i];
                p = out;
            }
        }
    }

    void Finish(Rgba& canvas, const ColorGrade& g, const RenderOptions& o) {
        if (o.grade) Raster::ApplyGrade(m_Layer, g);
        Raster::Blit(canvas, m_Layer, 0, 0, 1);
        for (const auto& r : m_Undrawable) Raster::Fill(canvas, r.x, r.y, r.w, r.h, UNDRAWABLE);
    }

private:
    Rgba m_Layer;
    ImageSource& m_Images;
    std::unordered_map<std::string, Rgba> m_Art;   // w = 0: the game can't draw it
    std::vector<PixelRect> m_Undrawable;
};

// Text on a dark plate, so it can be read over any art.
void Tag(Rgba& img, int x, int y, const std::string& s, uint32_t colour, int scale) {
    Raster::Fill(img, x - scale, y - scale, TextWidth(s, scale) + 2 * scale, 7 * scale, SHADE);
    Raster::Text(img, x, y, s, colour, scale);
}

// `s` cut to fit `width` pixels.
std::string Fit(const std::string& s, int width, int scale) {
    const int chars = (width + scale) / (4 * scale);
    if (static_cast<int>(s.size()) <= chars) return s;
    return chars <= 2 ? s.substr(0, std::max(chars, 0)) : s.substr(0, chars - 2) + "..";
}

// The editor look of a prop without an image.
void DrawInvisible(Rgba& img, const PixelRect& r, Marker::Kind kind, const std::string& id, int scale) {
    const uint32_t colour = kind == Marker::DOOR ? DOOR_BLUE : kind == Marker::WALL ? WALL_RED : OTHER_GRAY;
    Raster::Hatch(img, r.x, r.y, r.w, r.h, colour, 3 * scale);
    if (kind == Marker::DOOR) {
        Raster::Outline(img, r.x, r.y, r.w, r.h, colour);
        Tag(img, r.x + r.w / 2 - scale, r.y + r.h / 2 - 2 * scale, "D", WHITE, scale);
    } else if (kind != Marker::WALL) {
        Tag(img, r.x + 2 * scale, r.y + r.h / 2 - 2 * scale, id, WHITE, scale);
    }
}
void DrawInvisible(Rgba& img, const PixelRect& r, const CatalogEntry& e, int scale) {
    DrawInvisible(img, r,
                  e.id == GameConfig::PROP_INVISIBLE_DOOR ? Marker::DOOR
                  : e.walkable                            ? Marker::OTHER_INVISIBLE
                                                          : Marker::WALL,
                  std::to_string(e.id), scale);
}

// The image that stands for an entry; "" if the game draws nothing for it.
std::string EntryImage(const CatalogEntry& e, ImageSource& images) { return MapPreview::ImageOf(e, images); }

// ---- The map ----

glm::ivec2 CellStep(const std::string& direction) {
    switch (direction.empty() ? 'D' : direction[0]) {
        case 'U': return {0, -1};
        case 'L': return {-1, 0};
        case 'R': return {1, 0};
        default: return {0, 1};
    }
}

void DrawGrid(Rgba& img, const Scene& s, const Canvas& c, int scale) {
    const float pitch = Pitch(scale);
    const int w = Round(s.w * pitch), h = Round(s.h * pitch);
    for (int x = 1; x < s.w; ++x)
        Raster::Fill(img, c.ox + Round(x * pitch), c.oy, 1, h, x % 5 == 0 ? GRID_FIFTH : GRID);
    for (int y = 1; y < s.h; ++y)
        Raster::Fill(img, c.ox, c.oy + Round(y * pitch), w, 1, y % 5 == 0 ? GRID_FIFTH : GRID);
    Raster::Outline(img, c.ox - 1, c.oy - 1, w + 2, h + 2, BORDER);
    for (int x = 0; x < s.w; x += 5)
        Tag(img, c.ox + Round(x * pitch) + 2 * scale, c.oy - 8 * scale, std::to_string(x), WHITE, scale);
    for (int y = 0; y < s.h; y += 5) {
        const std::string n = std::to_string(y);
        Tag(img, c.ox - 2 * scale - TextWidth(n, scale), c.oy + Round(y * pitch) + 5 * scale, n, WHITE, scale);
    }
}

void DrawMarkers(Rgba& img, const Scene& s, const Canvas& c, const RenderOptions& o) {
    const int scale = Scale(o);
    auto cell = [&](int x, int y) {
        const PixelRect r = CellRect(x, y, scale);
        return PixelRect{c.ox + r.x, c.oy + r.y, r.w, r.h};
    };
    // Tints first, so they never cover a mark.
    for (const auto& m : s.markers) {
        const PixelRect r = cell(m.x, m.y);
        if (m.kind == Marker::SOLID && o.walls) Raster::Fill(img, r.x, r.y, r.w, r.h, SOLID_TINT);
        if ((m.kind == Marker::NPC_STANDS || m.kind == Marker::NPC_SOMETIMES) && o.walls)
            Raster::Fill(img, r.x, r.y, r.w, r.h, NPC_TINT);
        if (m.kind == Marker::SIGHT) {
            std::istringstream text(m.text);   // "<direction> <range>"
            std::string direction;
            int range = 0;
            text >> direction >> range;
            const glm::ivec2 step = CellStep(direction);
            for (int i = 1; i <= range; ++i) {
                const int x = m.x + step.x * i, y = m.y + step.y * i;
                if (x < 0 || y < 0 || x >= s.w || y >= s.h) break;
                const PixelRect seen = cell(x, y);
                Raster::Fill(img, seen.x, seen.y, seen.w, seen.h, SIGHT);
            }
        }
    }
    if (o.grid) DrawGrid(img, s, c, scale);
    for (const auto& m : s.markers) {
        const PixelRect r = cell(m.x, m.y);
        switch (m.kind) {
            case Marker::WALL:
            case Marker::DOOR:
            case Marker::OTHER_INVISIBLE:
                if (o.walls) DrawInvisible(img, r, m.kind, m.text, scale);
                break;
            case Marker::NPC_STANDS:
                if (o.walls) Raster::Outline(img, r.x, r.y, r.w, r.h, NPC_CYAN);
                break;
            case Marker::NPC_SOMETIMES:
                if (o.walls) Raster::DashedOutline(img, r.x, r.y, r.w, r.h, NPC_CYAN);
                break;
            case Marker::NPC_MOVES: Tag(img, r.x + 2 * scale, r.y + scale, "M", NPC_CYAN, scale); break;
            case Marker::NPC_HIDDEN:
                Raster::DashedOutline(img, r.x, r.y, r.w, r.h, NPC_CYAN);
                Tag(img, r.x + 2 * scale, r.y + 5 * scale, m.text, NPC_CYAN, scale);
                break;
            case Marker::NPC_COND: Tag(img, r.x + r.w - 4 * scale, r.y + scale, "?", NPC_CYAN, scale); break;
            case Marker::UNKNOWN_ID:
                Raster::Fill(img, r.x, r.y, r.w, r.h, SHADE);
                Raster::Outline(img, r.x, r.y, r.w, r.h, WALL_RED);
                Raster::Text(img, r.x + scale, r.y + 5 * scale, m.text, WHITE, scale);
                break;
            default: break;
        }
    }
    if (!o.warps) return;
    for (const auto& z : s.zones) {
        const PixelRect from = cell(z.x, z.y), to = cell(std::min(z.x + z.w, s.w) - 1, std::min(z.y + z.h, s.h) - 1);
        Raster::DashedOutline(img, from.x + 1, from.y + 1, to.x + to.w - from.x - 2, to.y + to.h - from.y - 2, ZONE_PINK);
        Tag(img, from.x + 2 * scale, from.y + 2 * scale, z.id, ZONE_PINK, scale);
    }
    for (const bool bad : {false, true})   // red over green where both are in a cell
        for (const auto& m : s.markers) {
            if (m.bad != bad) continue;
            const PixelRect r = cell(m.x, m.y);
            const uint32_t colour = bad ? WARP_RED : WARP_GREEN;
            if (m.kind == Marker::WARP_TO) Raster::Ring(img, r.x + r.w / 2, r.y + r.h / 2, 5 * scale, colour);
            if (m.kind == Marker::WARP_FROM) Raster::Outline(img, r.x, r.y, r.w, r.h, colour);
        }
    const auto labels = PlaceLabels(s, o);
    for (const auto& label : labels) {   // a line to the cell, if the label isn't right beside it
        const PixelRect r{c.ox + label.rect.x, c.oy + label.rect.y, label.rect.w, label.rect.h}, from = cell(label.x, label.y);
        const bool below = r.y > from.y;
        if ((below ? r.y - (from.y + from.h) : from.y - (r.y + r.h)) <= 2 * scale) continue;
        const int x = from.x + from.w / 2, to = std::clamp(x, r.x, r.x + r.w - 1);
        Raster::Line(img, x, below ? from.y + from.h : from.y - 1, to, below ? r.y - 1 : r.y + r.h, label.bad ? WARP_RED : WARP_GREEN);
    }
    for (const auto& label : labels)
        Tag(img, c.ox + label.rect.x + scale, c.oy + label.rect.y + scale, label.text, label.bad ? WARP_RED : WARP_GREEN, scale);
}

// What the window shows, kept inside the map's part of the image so the line can always be seen.
void DrawCamera(Rgba& img, const PixelRect& view, const Canvas& c, int scale) {
    const int left = std::max(view.x, 0), top = std::max(view.y, 0);
    const int right = std::min(view.x + view.w, c.w), bottom = std::min(view.y + view.h, c.h);
    for (int i = 0; i <= scale; ++i)
        Raster::Outline(img, left + i, top + i, right - left - 2 * i, bottom - top - 2 * i, i < scale ? WHITE : 0xFF000000);
}

// The map and its overlays (not the camera or the legend) on `img`, whose
// top-left pixel is pixel `at` of the whole picture, laid out on `canvas`. What
// reaches outside `img` is cut off, so a part comes out as the same pixels as
// in the whole picture.
void DrawMapPart(Rgba& img, glm::ivec2 at, const Scene& s, const Canvas& canvas, ImageSource& images, const ColorGrade& g,
                 const RenderOptions& o) {
    const int scale = Scale(o);
    Canvas c = canvas;
    c.ox -= at.x;
    c.oy -= at.y;
    Raster::Fill(img, c.ox, c.oy, Round(s.w * Pitch(scale)), Round(s.h * Pitch(scale)), NO_TILE);
    ArtLayer art(img.w, std::clamp(canvas.h - at.y, 0, img.h), images);   // the art stops where the legend starts
    const PixelRect inside{0, 0, img.w, img.h};
    for (size_t i : s.order) {
        PixelRect r = ToPixels(s.sprites[i].rect, scale);
        r.x += c.ox;
        r.y += c.oy;
        if (Overlap(r, inside)) art.Draw(s.spriteImage[i], r);
    }
    art.Light(s, c, scale);
    art.Finish(img, g, o);
    if (!o.plain) DrawMarkers(img, s, c, o);
}

// ---- What changed between two scenes ----

// A rectangle grown to hold others (empty until the first).
struct Bounds {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty = true;
    void Add(const PixelRect& r) {   // a negative size counts as its corners
        const int ax = std::min(r.x, r.x + r.w), ay = std::min(r.y, r.y + r.h);
        const int bx = std::max(r.x, r.x + r.w), by = std::max(r.y, r.y + r.h);
        if (empty) {
            x0 = ax, y0 = ay, x1 = bx, y1 = by;
            empty = false;
            return;
        }
        x0 = std::min(x0, ax), y0 = std::min(y0, ay), x1 = std::max(x1, bx), y1 = std::max(y1, by);
    }
    PixelRect Rect() const { return empty ? PixelRect{} : PixelRect{x0, y0, x1 - x0, y1 - y0}; }
};

bool operator==(const PixelRect& a, const PixelRect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

// The pixels anything drawn for marker `m` can touch: its cell, the tags that
// start in it (and may run past its right side), and a sight line.
PixelRect MarkerBounds(const Marker& m, const Scene& s, const Canvas& c, int scale) {
    auto cell = [&](int x, int y) {
        const PixelRect r = CellRect(x, y, scale);
        return PixelRect{c.ox + r.x, c.oy + r.y, r.w, r.h};
    };
    const PixelRect r = cell(m.x, m.y);
    Bounds b;
    b.Add({r.x - scale, r.y - scale, r.w + TextWidth(m.text, scale) + 8 * scale, r.h + 2 * scale});
    if (m.kind == Marker::SIGHT) {
        std::istringstream text(m.text);
        std::string direction;
        int range = 0;
        text >> direction >> range;
        const glm::ivec2 step = CellStep(direction);
        for (int i = 1; i <= range; ++i) {
            const int x = m.x + step.x * i, y = m.y + step.y * i;
            if (x < 0 || y < 0 || x >= s.w || y >= s.h) break;
            b.Add(cell(x, y));
        }
    }
    return b.Rect();
}

PixelRect ZoneBounds(const Zone& z, const Scene& s, const Canvas& c, int scale) {
    auto cell = [&](int x, int y) {
        const PixelRect r = CellRect(x, y, scale);
        return PixelRect{c.ox + r.x, c.oy + r.y, r.w, r.h};
    };
    const PixelRect from = cell(z.x, z.y), to = cell(std::min(z.x + z.w, s.w) - 1, std::min(z.y + z.h, s.h) - 1);
    Bounds b;
    b.Add(from);
    b.Add(to);
    b.Add({from.x + scale, from.y + scale, TextWidth(z.id, scale) + 2 * scale, 7 * scale});
    return b.Rect();
}

PixelRect LabelBounds(const WarpLabel& l, const Canvas& c, int scale) {
    const PixelRect cell = CellRect(l.x, l.y, scale);
    Bounds b;
    b.Add({c.ox + cell.x, c.oy + cell.y, cell.w, cell.h});
    b.Add({c.ox + l.rect.x - 1, c.oy + l.rect.y - 1, l.rect.w + 2, l.rect.h + 2});
    return b.Rect();
}

// Adds to `changed` the bounds of what isn't in both lists. Two lists of what
// is drawn, in drawing order, are matched in order (an item that changed, came
// or went is skipped over); the items matched are drawn in the same order in
// both, so outside `changed` the two pictures are the same.
template <typename T, typename Same, typename Where>
void Compare(const std::vector<T>& before, const std::vector<T>& after, Same same, Where where, Bounds& changed) {
    constexpr size_t LOOK = 64;   // how far ahead a match is looked for
    size_t i = 0, j = 0;
    while (i < before.size() && j < after.size()) {
        if (same(before[i], after[j])) {
            ++i, ++j;
            continue;
        }
        size_t skip = 0;
        bool inAfter = false;
        for (size_t k = 1; k <= LOOK && !skip; ++k) {
            if (j + k < after.size() && same(before[i], after[j + k])) skip = k, inAfter = true;
            else if (i + k < before.size() && same(before[i + k], after[j])) skip = k;
        }
        if (!skip) {   // changed in place
            changed.Add(where(before[i++]));
            changed.Add(where(after[j++]));
        } else if (inAfter) {
            while (skip--) changed.Add(where(after[j++]));
        } else {
            while (skip--) changed.Add(where(before[i++]));
        }
    }
    while (i < before.size()) changed.Add(where(before[i++]));
    while (j < after.size()) changed.Add(where(after[j++]));
}

// The pixels a light can change, on the canvas.
PixelRect LightBounds(const SceneLight& l, const Canvas& c, int scale) {
    const float k = PerUnit(scale);
    const glm::vec2 left = LightOrigin();
    const float cx = (l.point.x - left.x) * k + static_cast<float>(c.ox), cy = (left.y - l.point.y) * k + static_cast<float>(c.oy);
    const float r = l.point.radius * k;
    const int x0 = static_cast<int>(std::floor(cx - r)) - 1, y0 = static_cast<int>(std::floor(cy - r)) - 1;
    const int x1 = static_cast<int>(std::ceil(cx + r)) + 1, y1 = static_cast<int>(std::ceil(cy + r)) + 1;
    return {x0, y0, x1 - x0, y1 - y0};
}

bool SameLight(const SceneLight& a, const SceneLight& b) {
    return a.id == b.id && a.x == b.x && a.y == b.y && a.point.x == b.point.x && a.point.y == b.point.y &&
           a.point.radius == b.point.radius && a.point.rgb[0] == b.point.rgb[0] && a.point.rgb[1] == b.point.rgb[1] &&
           a.point.rgb[2] == b.point.rgb[2];
}

struct Drawn {   // a sprite as it is drawn
    const std::string* image;
    PixelRect rect;
};

std::vector<Drawn> SpritesDrawn(const Scene& s, const Canvas& c, int scale) {
    std::vector<Drawn> out;
    out.reserve(s.order.size());
    for (size_t i : s.order) {
        PixelRect r = ToPixels(s.sprites[i].rect, scale);
        r.x += c.ox;
        r.y += c.oy;
        out.push_back({&s.spriteImage[i], r});
    }
    return out;
}

// ---- The legend ----

struct LegendShape {
    int rowW, rowH, columns, rows, width, height;
};

LegendShape MeasureLegend(size_t count, int canvasW, int scale) {
    LegendShape l{};
    l.rowW = 200 * scale;
    l.rowH = 34 * scale;
    l.columns = std::max(canvasW / l.rowW, 1);
    l.rows = (static_cast<int>(count) + l.columns - 1) / l.columns;
    l.width = count == 0 ? 0 : l.columns * l.rowW;
    l.height = count == 0 ? 0 : l.rows * l.rowH + 4 * scale;
    return l;
}

// `entry`'s art inside `box`, shrunk if it is bigger; drawn when `art` is finished.
void DrawThumbnail(ArtLayer& art, const CatalogEntry& entry, const PixelRect& box, ImageSource& images, int scale) {
    const std::string image = EntryImage(entry, images);
    if (image.empty()) return;
    const LoadedImage& loaded = images.Load(image);
    int w = loaded.ok ? loaded.rgba.w * scale : box.w, h = loaded.ok ? loaded.rgba.h * scale : box.h;
    if (const int longest = std::max(w, h); longest > box.w) {
        w = std::max(w * box.w / longest, 1);
        h = std::max(h * box.w / longest, 1);
    }
    art.Draw(image, {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h});
}

void DrawLegend(Rgba& img, const std::vector<LegendRow>& rows, const LegendShape& l, int top, ImageSource& images,
                const ColorGrade& g, const RenderOptions& o) {
    const int scale = Scale(o), thumb = 32 * scale;
    ArtLayer art(img.w, img.h, images);
    std::vector<PixelRect> cells;
    for (size_t i = 0; i < rows.size(); ++i) {
        const int column = static_cast<int>(i) / l.rows, row = static_cast<int>(i) % l.rows;
        const PixelRect box{column * l.rowW + 2 * scale, top + 4 * scale + row * l.rowH, thumb, thumb};
        cells.push_back(box);
        Raster::Fill(img, box.x, box.y, box.w, box.h, PALETTE_CELL);
        DrawThumbnail(art, *rows[i].entry, box, images, scale);
    }
    art.Finish(img, g, o);
    for (size_t i = 0; i < rows.size(); ++i) {
        const CatalogEntry& e = *rows[i].entry;
        const PixelRect& box = cells[i];
        if (e.kind == EntryKind::NPC && !e.npcVisible) Raster::DashedOutline(img, box.x, box.y, box.w, box.h, NPC_CYAN);
        else if (e.images.empty()) DrawInvisible(img, {box.x + box.w / 4, box.y + box.h / 4, box.w / 2, box.h / 2}, e, scale);
        const int x = box.x + box.w + 4 * scale, width = l.rowW - thumb - 10 * scale;
        Raster::Text(img, x, box.y + 4 * scale, std::to_string(e.id), WHITE, 2 * scale);
        Raster::Text(img, x + TextWidth(std::to_string(e.id), 2 * scale) + 6 * scale, box.y + 9 * scale,
                     "X " + std::to_string(rows[i].count), OTHER_GRAY, scale);
        Raster::Text(img, x, box.y + 20 * scale, Fit(e.label, width, scale), WHITE, scale);
    }
}

// ---- The palette ----

constexpr EntryKind SECTIONS[] = {EntryKind::TILE, EntryKind::PROP, EntryKind::NPC, EntryKind::ITEM};
constexpr const char* SECTION_NAMES[] = {"TILES", "PROPS", "NPCS", "ITEMS"};

std::vector<const CatalogEntry*> SectionEntries(const MapCatalog& c, EntryKind kind) {
    std::vector<const CatalogEntry*> entries;
    for (const auto& e : c.Entries())
        if (e.kind == kind) entries.push_back(&e);
    std::sort(entries.begin(), entries.end(), [](const CatalogEntry* a, const CatalogEntry* b) { return a->id < b->id; });
    return entries;
}

struct PalettePage {
    std::vector<PaletteBox> boxes;
    std::vector<PixelRect> art;         // the sprite's rectangle, parallel to boxes
    std::vector<std::string> images;    // "" if nothing is drawn
    std::vector<int> textWidth;
    std::vector<std::pair<int, std::string>> headers;   // y, text
    int w = 0, h = 0;
};

PalettePage LayOutPalette(const MapCatalog& c, ImageSource& images, int scale) {
    PalettePage page;
    const int margin = 6 * scale, gap = 8 * scale, textH = 14 * scale + 5;
    const float pitch = Pitch(scale);
    page.w = 1024 * scale;
    int y = margin;
    for (size_t section = 0; section < std::size(SECTIONS); ++section) {
        page.headers.push_back({y, SECTION_NAMES[section]});
        y += 16 * scale;
        int x = margin, rowH = 0;
        for (const CatalogEntry* e : SectionEntries(c, SECTIONS[section])) {
            const std::string image = EntryImage(*e, images);
            PixelRect art{0, 0, Round(pitch), Round(pitch)};
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // the cells covered, relative to the anchor
            if (!image.empty()) {
                const LoadedImage& img = images.Load(image);
                const WorldRect world = MapLayout::Place(*e, 0, 0, img.ok ? img.rgba.w : 16, img.ok ? img.rgba.h : 16);
                art = ToPixels(world, scale);
                // Sprites reach a fraction of a pixel past their cells (the pitch is 63.9, not 64).
                const float slack = 0.5f * scale;
                x0 = std::min(0, static_cast<int>(std::floor((art.x + slack) / pitch)));
                y0 = std::min(0, static_cast<int>(std::floor((art.y + slack) / pitch)));
                x1 = std::max(0, static_cast<int>(std::ceil((art.x + art.w - slack) / pitch)) - 1);
                y1 = std::max(0, static_cast<int>(std::ceil((art.y + art.h - slack) / pitch)) - 1);
            }
            PaletteBox b{};
            b.entry = e;
            b.cellsW = x1 - x0 + 1;
            b.cellsH = y1 - y0 + 1;
            b.box.w = Round(b.cellsW * pitch);
            b.box.h = Round(b.cellsH * pitch);
            const int label = std::min(TextWidth(e->label, scale), 80 * scale);
            const int width = std::max({b.box.w, label, TextWidth(std::to_string(e->id), scale + 1)});
            if (x > margin && x + width > page.w - margin) {
                x = margin;
                y += rowH + gap;
                rowH = 0;
            }
            b.box.x = x;
            b.box.y = y;
            b.anchor = {x + Round(-x0 * pitch), y + Round(-y0 * pitch), Round(pitch), Round(pitch)};
            art.x += b.anchor.x;
            art.y += b.anchor.y;
            page.w = std::max(page.w, x + width + margin);
            page.boxes.push_back(b);
            page.art.push_back(art);
            page.images.push_back(image);
            page.textWidth.push_back(width);
            x += width + gap;
            rowH = std::max(rowH, b.box.h + textH);
        }
        y += rowH + 2 * gap;
    }
    page.h = y;
    return page;
}

std::string Count(size_t n, const std::string& noun) { return std::to_string(n) + " " + noun + (n == 1 ? "" : "s"); }

}  // namespace

glm::ivec2 CellToPixel(const Scene& s, const RenderOptions& o, int x, int y) {
    const Canvas c = MeasureMap(s, o);
    const float pitch = Pitch(Scale(o));
    return {c.ox + Round(x * pitch), c.oy + Round(y * pitch)};
}

PixelRect CameraView(const Scene& s, const RenderOptions& o, int x, int y) {
    const glm::vec2 centre = MapLayout::CellCentre(x, y);
    PixelRect r = ToPixels({centre.x, centre.y, static_cast<float>(WINDOW_WIDTH), static_cast<float>(WINDOW_HEIGHT)}, Scale(o));
    const Canvas c = MeasureMap(s, o);
    r.x += c.ox;
    r.y += c.oy;
    return r;
}

std::string CameraCells(const Scene& s, int x, int y) {
    auto range = [](int at, unsigned int window, int cells) {
        // How far from the player's cell a cell is still wholly on the screen.
        const float half = static_cast<float>(window) / 2 - GameConfig::EFFECTIVE_TILE_SIZE / 2;
        const int reach = static_cast<int>(half / GameConfig::EFFECTIVE_TILE_SIZE);
        return std::to_string(std::max(at - reach, 0)) + "-" + std::to_string(std::min(at + reach, cells - 1));
    };
    return "x " + range(x, WINDOW_WIDTH, s.w) + ", y " + range(y, WINDOW_HEIGHT, s.h);
}

std::vector<WarpLabel> WarpLabels(const Scene& s, const RenderOptions& o) {
    auto labels = PlaceLabels(s, o);
    const Canvas c = MeasureMap(s, o);
    for (auto& label : labels) {
        label.rect.x += c.ox;
        label.rect.y += c.oy;
    }
    return labels;
}

Rgba Thumbnail(const CatalogEntry& e, int size, ImageSource& images, const ColorGrade& g, const RenderOptions& o) {
    Rgba img = Rgba::Blank(size, size, PALETTE_CELL);
    ArtLayer art(size, size, images);
    DrawThumbnail(art, e, {0, 0, size, size}, images, e.kind == EntryKind::TILE ? std::max(size / 16, 1) : 1);
    art.Finish(img, g, o);
    if (e.images.empty()) DrawInvisible(img, {size / 4, size / 4, size / 2, size / 2}, e, 1);
    return img;
}

std::vector<LegendRow> LegendRows(const Scene& s, const MapCatalog& c) {
    std::map<int, int> tiles;
    for (const auto& sprite : s.sprites)
        if (sprite.kind == EntryKind::TILE) ++tiles[sprite.id];
    std::vector<LegendRow> rows;
    for (const auto& [id, count] : tiles)
        if (const CatalogEntry* e = c.Find(id, true)) rows.push_back({e, count});
    for (const auto& [id, count] : s.idCounts)
        if (const CatalogEntry* e = c.Find(id, false)) rows.push_back({e, count});
    return rows;
}

Rgba Render(const Scene& s, const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o) {
    const int scale = Scale(o);
    const Canvas canvas = MeasureMap(s, o);
    const auto rows = o.legend && !o.plain ? LegendRows(s, c) : std::vector<LegendRow>{};
    const LegendShape legend = MeasureLegend(rows.size(), canvas.w, scale);

    Rgba img = Rgba::Blank(std::max(canvas.w, legend.width), canvas.h + legend.height, OUTSIDE);
    DrawMapPart(img, {0, 0}, s, canvas, images, g, o);
    if (o.camera.x >= 0) DrawCamera(img, CameraView(s, o, o.camera.x, o.camera.y), canvas, scale);
    if (o.plain) return img;
    if (!rows.empty()) DrawLegend(img, rows, legend, canvas.h, images, g, o);
    return img;
}

std::optional<PixelRect> ChangedPart(const Scene& before, const Scene& after, const RenderOptions& o) {
    if ((o.legend && !o.plain) || o.camera.x >= 0) return std::nullopt;   // the legend's counts; the camera's clamping
    if (before.w != after.w || before.h != after.h) return std::nullopt;
    const Canvas canvas = MeasureMap(before, o), other = MeasureMap(after, o);
    if (canvas.ox != other.ox || canvas.oy != other.oy || canvas.w != other.w || canvas.h != other.h) return std::nullopt;
    const int scale = Scale(o);
    Bounds changed;
    Compare(
        SpritesDrawn(before, canvas, scale), SpritesDrawn(after, canvas, scale),
        [](const Drawn& a, const Drawn& b) { return a.rect == b.rect && *a.image == *b.image; },
        [](const Drawn& d) { return d.rect; }, changed);
    if (before.lighting != after.lighting) return std::nullopt;   // every pixel of art
    if (after.lighting)
        Compare(before.lights, after.lights, SameLight, [&](const SceneLight& l) { return LightBounds(l, canvas, scale); },
                changed);
    if (!o.plain) {
        Compare(
            before.markers, after.markers,
            [](const Marker& a, const Marker& b) {
                return a.kind == b.kind && a.x == b.x && a.y == b.y && a.bad == b.bad && a.text == b.text;
            },
            [&](const Marker& m) { return MarkerBounds(m, m.kind == Marker::SIGHT ? after : before, canvas, scale); },
            changed);
        if (o.warps) {
            Compare(
                before.zones, after.zones,
                [](const Zone& a, const Zone& b) { return a.id == b.id && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; },
                [&](const Zone& z) { return ZoneBounds(z, before, canvas, scale); }, changed);
            Compare(
                PlaceLabels(before, o), PlaceLabels(after, o),
                [](const WarpLabel& a, const WarpLabel& b) {
                    return a.x == b.x && a.y == b.y && a.bad == b.bad && a.rect == b.rect && a.text == b.text;
                },
                [&](const WarpLabel& l) { return LabelBounds(l, canvas, scale); }, changed);
        }
    }
    PixelRect part = changed.Rect();
    const int x0 = std::max(part.x, 0), y0 = std::max(part.y, 0);
    const int x1 = std::min(part.x + part.w, canvas.w), y1 = std::min(part.y + part.h, canvas.h);
    if (x1 <= x0 || y1 <= y0) return PixelRect{};
    part = {x0, y0, x1 - x0, y1 - y0};
    // Past half the picture, drawing it all is about as quick.
    if (static_cast<int64_t>(part.w) * part.h * 2 > static_cast<int64_t>(canvas.w) * canvas.h) return std::nullopt;
    return part;
}

void RenderPart(Rgba& picture, const PixelRect& part, const Scene& s, ImageSource& images, const ColorGrade& g,
                const RenderOptions& o) {
    const int x0 = std::max(part.x, 0), y0 = std::max(part.y, 0);
    const int x1 = std::min(part.x + part.w, picture.w), y1 = std::min(part.y + part.h, picture.h);
    if (x1 <= x0 || y1 <= y0) return;
    Rgba img = Rgba::Blank(x1 - x0, y1 - y0, OUTSIDE);
    DrawMapPart(img, {x0, y0}, s, MeasureMap(s, o), images, g, o);
    for (int y = 0; y < img.h; ++y)
        std::copy_n(img.px.begin() + static_cast<ptrdiff_t>(y) * img.w, img.w,
                    picture.px.begin() + static_cast<ptrdiff_t>(y0 + y) * picture.w + x0);
}

std::vector<PaletteBox> PaletteLayout(const MapCatalog& c, ImageSource& images, const RenderOptions& o) {
    return LayOutPalette(c, images, Scale(o)).boxes;
}

std::string FreeIds(const std::set<int>& used) {
    std::ostringstream out;
    int next = 1;
    for (int id : used) {
        if (id < next) continue;
        if (id - next == 1) out << next << ", ";
        else if (id > next) out << next << '-' << id - 1 << ", ";
        next = id + 1;
    }
    out << next << '+';
    return out.str();
}

Rgba RenderPalette(const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o,
                   std::string& summary) {
    const int scale = Scale(o), margin = 6 * scale;
    const PalettePage page = LayOutPalette(c, images, scale);

    // The unused ids, wrapped to the page.
    std::set<int> tileIds, propIds;
    for (const auto& e : c.Entries()) (e.kind == EntryKind::TILE ? tileIds : propIds).insert(e.id);
    std::vector<std::string> footer;
    for (const std::string& text : {"FREE IDS: " + FreeIds(propIds), "FREE TILE IDS: " + FreeIds(tileIds)}) {
        std::istringstream words(text);
        std::string line;
        for (std::string word; words >> word;) {
            if (!line.empty() && TextWidth(line + " " + word, scale) > page.w - 2 * margin) {
                footer.push_back(line);
                line.clear();
            }
            line += (line.empty() ? "" : " ") + word;
        }
        footer.push_back(line);
    }

    Rgba img = Rgba::Blank(page.w, page.h + static_cast<int>(footer.size()) * 8 * scale + margin, OUTSIDE);
    for (const auto& [y, text] : page.headers) Raster::Text(img, margin, y, text, ANCHOR_YELLOW, 2 * scale);
    ArtLayer art(img.w, img.h, images);
    for (size_t i = 0; i < page.boxes.size(); ++i) {
        const PixelRect& b = page.boxes[i].box;
        Raster::Fill(img, b.x, b.y, b.w, b.h, PALETTE_CELL);
        if (!page.images[i].empty()) art.Draw(page.images[i], page.art[i]);
    }
    art.Finish(img, g, o);

    const float pitch = Pitch(scale);
    for (size_t i = 0; i < page.boxes.size(); ++i) {
        const PaletteBox& b = page.boxes[i];
        const CatalogEntry& e = *b.entry;
        for (int x = 1; x < b.cellsW; ++x) Raster::Fill(img, b.box.x + Round(x * pitch), b.box.y, 1, b.box.h, GRID);
        for (int y = 1; y < b.cellsH; ++y) Raster::Fill(img, b.box.x, b.box.y + Round(y * pitch), b.box.w, 1, GRID);
        if (e.kind == EntryKind::NPC && !e.npcVisible) {
            const int inset = 3 * scale;   // clear of the anchor's outline
            Raster::DashedOutline(img, b.box.x + inset, b.box.y + inset, b.box.w - 2 * inset, b.box.h - 2 * inset, NPC_CYAN);
        } else if (e.images.empty()) DrawInvisible(img, b.box, e, scale);
        const bool solid = e.kind == EntryKind::ITEM || (e.kind != EntryKind::NPC && !e.walkable);
        for (int row = 0; solid && row < 4 * scale; ++row)
            Raster::Fill(img, b.box.x + b.box.w - 1 - (4 * scale - row), b.box.y + 1 + row, 4 * scale - row, 1, WALL_RED);
        Raster::Outline(img, b.anchor.x, b.anchor.y, b.anchor.w, b.anchor.h, ANCHOR_YELLOW);
        const int text = b.box.y + b.box.h + 2 * scale;
        Raster::Text(img, b.box.x, text, std::to_string(e.id), WHITE, scale + 1);
        Raster::Text(img, b.box.x, text + 5 * (scale + 1) + 2 * scale, Fit(e.label, page.textWidth[i], scale), OTHER_GRAY,
                     scale);
    }
    int y = page.h;
    for (const auto& line : footer) {
        Raster::Text(img, margin, y, line, WHITE, scale);
        y += 8 * scale;
    }

    summary = Count(SectionEntries(c, EntryKind::TILE).size(), "tile") + ", " +
              Count(SectionEntries(c, EntryKind::PROP).size(), "prop") + ", " +
              Count(SectionEntries(c, EntryKind::NPC).size(), "NPC") + ", " +
              Count(SectionEntries(c, EntryKind::ITEM).size(), "item");
    return img;
}

}  // namespace MapPreview
