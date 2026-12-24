#include "SpriteAnimation.hpp"

#include "ResourceManager.hpp"
#include "Util/Image.hpp"

#include <algorithm>

AnimationClock::AnimationClock(std::size_t frames, double intervalMs)
    : m_Frames(std::max<std::size_t>(frames, 1)), m_Interval(intervalMs > 0 ? intervalMs : 1) {}

void AnimationClock::Advance(double ms) {
    if (!m_Playing || m_Frames < 2) return;
    m_Elapsed += ms;
    const auto steps = static_cast<std::size_t>(m_Elapsed / m_Interval);
    if (steps == 0) return;
    m_Elapsed -= static_cast<double>(steps) * m_Interval;
    m_Index += steps;
    if (m_Index >= m_Frames) m_Index = 0;   // straight back to the first: no flicker on the last
}

void AnimationClock::SetIndex(std::size_t index) { m_Index = std::min(index, m_Frames - 1); }

void AnimationClock::Restart() {
    m_Index = 0;
    m_Elapsed = 0;
}

SpriteAnimation::SpriteAnimation(const std::vector<std::string>& paths, double intervalMs, bool play)
    : m_Clock(paths.size(), intervalMs) {
    m_Frames.reserve(paths.size());
    for (const auto& path : paths) m_Frames.push_back(ResourceManager::GetImageStore().Get(path));
    if (play) m_Clock.Play();
}

void SpriteAnimation::Draw(const Core::Matrices& data) {
    if (!m_Frames.empty()) m_Frames[m_Clock.Index()]->Draw(data);
}

glm::vec2 SpriteAnimation::GetSize() const {
    return m_Frames.empty() ? glm::vec2{0.0f, 0.0f} : m_Frames[m_Clock.Index()]->GetSize();
}
