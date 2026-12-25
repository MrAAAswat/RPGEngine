#include "MapRenderer.hpp"

#include "Camera.hpp"   // ScreenProjection
#include "GameConfig.hpp"
#include "Map.hpp"
#include "MapObject.hpp"
#include "ResourceManager.hpp"
#include "SpriteAnimation.hpp"
#include "Util/Image.hpp"

void MapRenderer::Add(const MapObject& object) {
    ++m_Objects;
    if (!object.IsVisible() || !object.HasDrawable()) return;
    Core::Drawable& drawable = *object.Drawable();
    DrawSource s;
    s.translation = object.m_Transform.translation;
    s.scale = object.m_Transform.scale;
    s.rotation = object.m_Transform.rotation;
    s.pivot = object.Pivot();
    s.size = drawable.GetSize();
    s.z = object.GetZIndex();
    s.spot = SpotOf(object.Drawable());
    m_Sources.push_back(s);
    m_Drawables.push_back(&drawable);
}

TextureAtlas::Spot MapRenderer::SpotOfImage(const std::shared_ptr<Util::Image>& image) {
    if (!image) return {};
    auto known = m_Known.find(image.get());
    if (known == m_Known.end())
        known = m_Known.emplace(image.get(), Known{image, m_Batch.SpotOf(ResourceManager::PathOf(image.get()))}).first;
    return known->second.spot;
}

TextureAtlas::Spot MapRenderer::SpotOf(const std::shared_ptr<Core::Drawable>& drawable) {
    // The image it draws now: itself, or an animation's frame; anything else is drawn alone.
    if (const auto image = std::dynamic_pointer_cast<Util::Image>(drawable)) return SpotOfImage(image);
    if (const auto* animation = dynamic_cast<const SpriteAnimation*>(drawable.get())) return SpotOfImage(animation->Frame());
    return {};
}

bool MapRenderer::GroundReady(const Map& map) {
    const MapGroundMesh& ground = map.Ground();
    if (ground.Version() == m_GroundVersion) return m_GroundBuffered;
    m_GroundVersion = ground.Version();
    m_GroundBuffered = false;
    m_GroundFrame = {};
    if (ground.Empty()) return false;

    // Every picture the ground shows, the water's frames too, on one page; else tile by tile.
    int page = -1;
    bool onePage = true;
    auto put = [&](const TextureAtlas::Spot& spot) {
        if (!spot.Placed() || (page >= 0 && spot.page != page)) onePage = false;
        if (page < 0) page = spot.page;
        return spot;
    };
    std::vector<GroundInstance> instances;
    instances.reserve(ground.Tiles().size());
    for (const std::size_t i : ground.Order()) {
        const GroundTile& tile = ground.Tiles()[i];
        const std::shared_ptr<Core::Drawable> picture = map.GroundPicture(tile);
        GroundInstance instance{};
        TextureAtlas::Spot spot;
        if (picture) {
            if (tile.water) {
                const auto* water = dynamic_cast<const SpriteAnimation*>(picture.get());
                if (!water || water->Frames().empty()) return false;
                for (const auto& frame : water->Frames()) {
                    if (frame->GetSize() != water->Frames().front()->GetSize()) return false;   // one matrix for all
                    put(SpotOfImage(frame));
                }
            } else {
                spot = put(SpotOf(picture));
            }
            // MapDrawList::Model's matrix, but for its place (the shader puts its column's x and row's y in).
            DrawSource s;
            s.scale = {GameConfig::SCALE, GameConfig::SCALE};
            s.size = picture->GetSize();
            s.z = tile.z;
            const glm::mat4 model = MapDrawList::Model(s);
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r) instance.model[c * 4 + r] = model[c][r];
        }   // without a picture its matrix is all 0s: a quad of no size, nothing drawn
        instance.spot[0] = spot.x;
        instance.spot[1] = spot.y;
        instance.spot[2] = spot.width;
        instance.spot[3] = spot.height;
        instance.cell[0] = static_cast<std::int32_t>(tile.column);
        instance.cell[1] = static_cast<std::int32_t>(tile.row);
        instance.cell[2] = tile.water ? 1 : 0;
        instances.push_back(instance);
    }
    if (!onePage || page < 0) return false;
    m_GroundBuffered = m_Batch.SetGround(instances, ground.Columns().size(), ground.Rows().size());
    m_GroundFrame.page = page;
    return m_GroundBuffered;
}

void MapRenderer::AddGround(const Map& map) {
    const MapGroundMesh& ground = map.Ground();
    m_Objects += ground.Tiles().size();
    if (GroundReady(map)) {
        // One sprite a z-group, where the group's tiles were in the order (after the player,
        // before the map's other things); the batch draws its rows near the window.
        m_GroundFrame.ranges.clear();
        for (std::size_t g = 0; g < ground.Groups().size(); ++g) {
            m_GroundFrame.ranges.push_back(ground.ShownRange(g));
            if (m_GroundFrame.ranges.back().first == m_GroundFrame.ranges.back().second) continue;
            DrawSource s;
            s.z = ground.Groups()[g].z;
            s.ground = static_cast<int>(g);
            s.spot.page = m_GroundFrame.page;
            m_Sources.push_back(s);
            m_Drawables.push_back(nullptr);
        }
        if (const auto water = map.GroundWater())
            m_GroundFrame.water = SpotOfImage(water->Frame());
        m_Batch.SetPlaces(ground.Columns(), ground.Rows());
        return;
    }
    // Tile by tile, as each tile was a sprite of its own.
    for (const GroundTile& tile : ground.Tiles()) {
        if (!ground.Shown(tile)) continue;
        const std::shared_ptr<Core::Drawable> picture = map.GroundPicture(tile);
        if (!picture) continue;
        DrawSource s;
        s.translation = ground.At(tile);
        s.scale = {GameConfig::SCALE, GameConfig::SCALE};
        s.size = picture->GetSize();
        s.z = tile.z;
        s.spot = SpotOf(picture);
        m_Sources.push_back(s);
        m_Drawables.push_back(picture.get());
    }
}

void MapRenderer::Draw(const Map& map, const MapObject* player) {
    m_Sources.clear();
    m_Drawables.clear();
    m_Objects = 0;
    // The player stands on a map: with none loaded (the title page) it isn't drawn. PTSD's
    // renderer had it under the page, at the page's z, added before it.
    if (player && (!map.DrawOrder().empty() || !map.Ground().Empty())) Add(*player);
    AddGround(map);   // the tiles were added first
    for (const auto& object : map.DrawOrder()) Add(*object);

    const std::vector<BatchSprite> sprites = MapDrawList::Build(m_Sources);
    const glm::mat4 viewProjection = Camera::ScreenProjection();
    m_Batch.Draw(
        sprites, MapDrawList::Runs(sprites), viewProjection,
        [&](const BatchSprite& sprite) { m_Drawables[sprite.source]->Draw({sprite.model, viewProjection}); },
        m_GroundBuffered ? &m_GroundFrame : nullptr);
}
