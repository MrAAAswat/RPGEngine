#include "Util/Renderer.hpp"

#include <unordered_set>

#include "Util/Logger.hpp"

namespace Util {
Renderer::Renderer(const std::vector<std::shared_ptr<GameObject>> &children)
    : m_Children(children) {}

void Renderer::AddChild(const std::shared_ptr<GameObject> &child) {
    m_Children.push_back(child);
}

void Renderer::RemoveChild(std::shared_ptr<GameObject> child) {
    m_Children.erase(std::remove(m_Children.begin(), m_Children.end(), child),
                     m_Children.end());
}

void Renderer::RemoveChildren(
    const std::vector<std::shared_ptr<GameObject>> &children) {
    std::unordered_set<const GameObject *> gone;
    gone.reserve(children.size());
    for (const auto &child : children) {
        gone.insert(child.get());
    }
    m_Children.erase(std::remove_if(m_Children.begin(), m_Children.end(),
                                    [&](const std::shared_ptr<GameObject> &c) {
                                        return gone.count(c.get()) > 0;
                                    }),
                     m_Children.end());
}

void Renderer::AddChildren(
    const std::vector<std::shared_ptr<GameObject>> &children) {
    m_Children.reserve(m_Children.size() + children.size());
    m_Children.insert(m_Children.end(), children.begin(), children.end());
}

void Renderer::Update() {
    // (RPGEngine) Every object, each before its children, in the order they
    // were added; an invisible one's children are still drawn.
    std::vector<GameObject *> all;
    all.reserve(m_Children.size());
    std::vector<GameObject *> stack;
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it) {
        stack.push_back(it->get());
    }
    while (!stack.empty()) {
        GameObject *curr = stack.back();
        stack.pop_back();
        all.push_back(curr);
        const auto &children = curr->GetChildren();
        for (auto it = children.rbegin(); it != children.rend(); ++it) {
            stack.push_back(it->get());
        }
    }
    // Back to front, only what is visible and has something to draw. The
    // depth test keeps the first fragment drawn at a depth, so of objects with
    // the same z the one added last is drawn first: it stays on top, as a
    // painter's last stroke would (and as the engine's map preview draws
    // them). This used to be a heap, which left ties in no defined order.
    std::vector<GameObject *> drawList;
    drawList.reserve(all.size());
    for (auto it = all.rbegin(); it != all.rend(); ++it) {
        if ((*it)->IsVisible() && (*it)->HasDrawable()) {
            drawList.push_back(*it);
        }
    }
    std::stable_sort(drawList.begin(), drawList.end(),
                     [](const GameObject *a, const GameObject *b) {
                         return a->GetZIndex() < b->GetZIndex();
                     });
    m_LastFrame = {all.size(), drawList.size()};
    for (GameObject *object : drawList) {
        object->Draw();
    }
}
} // namespace Util
