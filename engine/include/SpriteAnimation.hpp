#pragma once
// Pictures that change by themselves: walk cycles, the water (phase 33). Their time is the
// game's frame time (GameInput::DeltaMs), handed to Advance by whatever moves them
// (Character::Update, and Map::Update for the water); drawing never advances them, and
// nothing reads the real clock, so a scripted run draws the same frame every time.
// AnimationClock is the timing alone (pure, tested); SpriteAnimation draws its frame from
// images the image store shares (ResourceManager::GetImageStore), one texture per file.
#include "Core/Drawable.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace Util {
class Image;
}

// Which of `frames` frames shows, `intervalMs` each, looping straight back to the first.
// Time left over is kept, so the frames don't drift, also across a pause (as PTSD's
// animations with RPGEngine's FIX 1 and FIX 2 did).
class AnimationClock {
public:
    AnimationClock(std::size_t frames, double intervalMs);

    void Advance(double ms);   // nothing while paused
    void Play() { m_Playing = true; }
    void Pause() { m_Playing = false; }
    bool Playing() const { return m_Playing; }
    void SetIndex(std::size_t index);   // past the last frame: the last
    void Restart();                     // the first frame, no time left over
    std::size_t Index() const { return m_Index; }
    std::size_t Frames() const { return m_Frames; }

private:
    std::size_t m_Frames;
    double m_Interval;
    double m_Elapsed = 0;   // since the frame last changed
    std::size_t m_Index = 0;
    bool m_Playing = false;
};

class SpriteAnimation : public Core::Drawable {
public:
    // `paths` as the image store takes them; `play` starts the clock.
    SpriteAnimation(const std::vector<std::string>& paths, double intervalMs, bool play = false);

    void Draw(const Core::Matrices& data) override;   // the current frame; never advances
    glm::vec2 GetSize() const override;

    void Advance(double ms) { m_Clock.Advance(ms); }
    void Play() { m_Clock.Play(); }
    void Pause() { m_Clock.Pause(); }
    void SetCurrentFrame(std::size_t index) { m_Clock.SetIndex(index); }
    void Restart() { m_Clock.Restart(); }
    std::size_t GetCurrentFrameIndex() const { return m_Clock.Index(); }
    std::size_t GetFrameCount() const { return m_Frames.size(); }
    // The image drawn now (null without frames): the map's batch draws it from its atlas.
    std::shared_ptr<Util::Image> Frame() const { return m_Frames.empty() ? nullptr : m_Frames[m_Clock.Index()]; }
    const std::vector<std::shared_ptr<Util::Image>>& Frames() const { return m_Frames; }

private:
    std::vector<std::shared_ptr<Util::Image>> m_Frames;
    AnimationClock m_Clock;
};
