#pragma once
// The game's random numbers (GameContext::Random). The same seed gives the same
// numbers on every platform, so a scripted run plays the same everywhere.
#include <cstdint>
#include <random>

class RandomService {
public:
    explicit RandomService(uint32_t seed = 1) : m_Engine(seed) {}
    void Seed(uint32_t seed) { m_Engine.seed(seed); }

    // 0 to n - 1; 0 if n is less than 1. (Not std::uniform_int_distribution: that differs between compilers.)
    int Below(int n) { return n < 1 ? 0 : static_cast<int>(m_Engine() % static_cast<uint32_t>(n)); }
    // From 0 up to, but not including, 1.
    float Unit() { return static_cast<float>(m_Engine() >> 8) / 16777216.0f; }

private:
    std::mt19937 m_Engine;
};
