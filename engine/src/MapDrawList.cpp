#include "MapDrawList.hpp"

#include "Util/Transform.hpp"
#include "Util/TransformUtils.hpp"

#include <algorithm>
#include <numeric>

namespace MapDrawList {

glm::mat4 Model(const DrawSource& s) {
    if (s.rotation == 0.0f) {
        // What the steps below come to without a turn (the map's things), product by product
        // as glm makes them: a product with glm's 1s and 0s changes no float, so the result is
        // the same to the bit (MapDrawListTest), without the projection Util::
        // ConvertToUniformBufferData builds for every call (a third of a millisecond for
        // NTUT's 500 sprites in a Debug build).
        const glm::vec2 scaled = s.scale * s.size;
        const glm::vec2 shift = (s.pivot / s.size) * -1.0f;
        glm::mat4 model(1.0f);
        model[0][0] = scaled.x;
        model[1][1] = scaled.y;
        model[3] = {scaled.x * shift.x + s.translation.x, scaled.y * shift.y + s.translation.y, s.z, 1.0f};
        return model;
    }
    // GameObject::Draw, step by step, so the floats are the ones PTSD's renderer makes.
    Util::Transform transform;
    transform.translation = s.translation;
    transform.rotation = s.rotation;
    transform.scale = s.scale;
    auto data = Util::ConvertToUniformBufferData(transform, s.size, s.z);
    data.m_Model = glm::translate(data.m_Model, glm::vec3{s.pivot / s.size, 0} * -1.0F);
    return data.m_Model;
}

std::vector<BatchSprite> Build(const std::vector<DrawSource>& sources) {
    // Renderer::Update: the list from the last added to the first, then a stable sort by z.
    std::vector<std::size_t> order(sources.size());
    std::iota(order.rbegin(), order.rend(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return sources[a].z < sources[b].z; });
    std::vector<BatchSprite> sprites;
    sprites.reserve(order.size());
    for (const std::size_t i : order)   // a ground group's tiles have their own matrices
        sprites.push_back({sources[i].ground >= 0 ? glm::mat4(1.0f) : Model(sources[i]), sources[i].spot, i,
                           sources[i].ground});
    return sprites;
}

std::vector<DrawRun> Runs(const std::vector<BatchSprite>& sprites) {
    std::vector<DrawRun> runs;
    for (std::size_t i = 0; i < sprites.size(); ++i) {
        const int page = sprites[i].spot.page;
        if (sprites[i].ground >= 0) {
            if (!runs.empty() && runs.back().ground) {
                ++runs.back().count;
                continue;
            }
            runs.push_back({page, i, 1, true});
            continue;
        }
        if (page >= 0 && !runs.empty() && !runs.back().ground && runs.back().page == page) {
            ++runs.back().count;
            continue;
        }
        runs.push_back({page, i, 1, false});
    }
    return runs;
}

}  // namespace MapDrawList
