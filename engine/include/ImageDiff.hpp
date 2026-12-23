#pragma once
// How two pictures of the same size differ, pixel by pixel: for comparing
// play-script dumps before and after a change (--compare-dumps). No SDL.
#include "Raster.hpp"

#include <string>

struct ImageDiffResult {
    std::string error;    // "" or why they can't be compared (their sizes differ)
    long differing = 0;   // pixels whose colour differs in any channel
    int maxDelta = 0;     // the largest difference of one channel, 0 to 255
    int x0 = -1, y0 = -1, x1 = -1, y1 = -1;   // the box around them, inclusive; -1 if none
};

namespace ImageDiff {
ImageDiffResult Compare(const Rgba& a, const Rgba& b);
}
