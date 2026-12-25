#include "MapRenderer.hpp"

#include "Camera.hpp"   // ScreenProjection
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
    s.spot = SpotOf(object);
    m_Sources.push_back(s);
    m_Drawables.push_back(&drawable);
}

TextureAtlas::Spot MapRenderer::SpotOf(const MapObject& object) {
    // The image it draws now: itself, or an animation's frame; anything else is drawn alone.
    const std::shared_ptr<Core::Drawable>& drawable = object.Drawable();
    std::shared_ptr<Util::Image> frame;
    const Util::Image* image = dynamic_cast<const Util::Image*>(drawable.get());
    if (!image) {
        if (const auto* animation = dynamic_cast<const SpriteAnimation*>(drawable.get())) frame = animation->Frame();
        image = frame.get();
    }
    if (!image) return {};
    auto known = m_Known.find(image);
    if (known == m_Known.end()) {
        std::shared_ptr<const void> keep = frame ? std::shared_ptr<const void>(frame) : std::shared_ptr<const void>(drawable);
        known = m_Known.emplace(image, Known{std::move(keep), m_Batch.SpotOf(ResourceManager::PathOf(image))}).first;
    }
    return known->second.spot;
}

void MapRenderer::Draw(const Map& map, const MapObject* player) {
    m_Sources.clear();
    m_Drawables.clear();
    m_Objects = 0;
    // The player stands on a map: with none loaded (the title page) it isn't drawn. PTSD's
    // renderer had it under the page, at the page's z, added before it.
    if (player && !map.DrawOrder().empty()) Add(*player);
    for (const auto& object : map.DrawOrder()) Add(*object);

    const std::vector<BatchSprite> sprites = MapDrawList::Build(m_Sources);
    const glm::mat4 viewProjection = Camera::ScreenProjection();
    m_Batch.Draw(sprites, MapDrawList::Runs(sprites), viewProjection, [&](const BatchSprite& sprite) {
        m_Drawables[sprite.source]->Draw({sprite.model, viewProjection});
    });
}
