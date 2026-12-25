#pragma once
// Numbers about drawing, for --perf and play scripts: how long frames took.
// (What the map drew in a frame is Map::DrawnCounts.) No SDL or GL.
#include <cstddef>
#include <string>
#include <vector>

// The times of the last `capacity` frames, in milliseconds, and the mean of all.
class FrameTimes {
public:
    explicit FrameTimes(size_t capacity = 36000);   // ten minutes at 60 frames a second

    void Add(float ms);
    size_t Total() const { return m_Total; }   // every frame added
    size_t Kept() const { return m_Times.size(); }
    float Mean() const { return m_Total == 0 ? 0.0f : static_cast<float>(m_Sum / static_cast<double>(m_Total)); }
    float KeptMean() const;                 // the mean of the frames kept; 0 if none
    std::vector<float> InOrder() const;     // the frames kept, oldest first
    // The nearest-rank percentile (0 to 100) of the frames kept; 0 if none.
    float Percentile(float p) const;
    // "PERF frames=1800 mean=10.07 p50=9.98 p95=11.20 max=14.10 ms"; the percentiles
    // are of the frames kept.
    std::string Line() const;

private:
    size_t m_Capacity, m_Next = 0, m_Total = 0;
    double m_Sum = 0;
    std::vector<float> m_Times;
};
