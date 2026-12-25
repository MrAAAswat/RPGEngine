#include "RenderStats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

FrameTimes::FrameTimes(size_t capacity) : m_Capacity(std::max<size_t>(capacity, 1)) {}

void FrameTimes::Add(float ms) {
    if (m_Times.size() < m_Capacity) m_Times.push_back(ms);
    else m_Times[m_Next] = ms;
    m_Next = (m_Next + 1) % m_Capacity;
    ++m_Total;
    m_Sum += ms;
}

float FrameTimes::KeptMean() const {
    if (m_Times.empty()) return 0.0f;
    double sum = 0;
    for (float ms : m_Times) sum += ms;
    return static_cast<float>(sum / static_cast<double>(m_Times.size()));
}

std::vector<float> FrameTimes::InOrder() const {
    if (m_Times.size() < m_Capacity) return m_Times;
    std::vector<float> times(m_Times.begin() + static_cast<std::ptrdiff_t>(m_Next), m_Times.end());
    times.insert(times.end(), m_Times.begin(), m_Times.begin() + static_cast<std::ptrdiff_t>(m_Next));
    return times;
}

float FrameTimes::Percentile(float p) const {
    if (m_Times.empty()) return 0.0f;
    std::vector<float> sorted = m_Times;
    std::sort(sorted.begin(), sorted.end());
    const float clamped = std::min(std::max(p, 0.0f), 100.0f);
    const size_t rank = static_cast<size_t>(std::ceil(clamped / 100.0f * static_cast<float>(sorted.size())));
    return sorted[rank == 0 ? 0 : rank - 1];
}

std::string FrameTimes::Line() const {
    char line[160];
    std::snprintf(line, sizeof(line), "PERF frames=%zu mean=%.2f p50=%.2f p95=%.2f max=%.2f ms", m_Total, Mean(),
                  Percentile(50), Percentile(95), Percentile(100));
    return line;
}
