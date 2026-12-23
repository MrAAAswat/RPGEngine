#include "ImageDiff.hpp"

#include <algorithm>
#include <cstdlib>

ImageDiffResult ImageDiff::Compare(const Rgba& a, const Rgba& b) {
    ImageDiffResult result;
    if (a.w != b.w || a.h != b.h) {
        result.error = "the sizes differ: " + std::to_string(a.w) + "x" + std::to_string(a.h) + " and " +
                       std::to_string(b.w) + "x" + std::to_string(b.h);
        return result;
    }
    for (int y = 0; y < a.h; ++y) {
        for (int x = 0; x < a.w; ++x) {
            const size_t i = static_cast<size_t>(y) * a.w + x;
            const uint32_t p = a.px[i], q = b.px[i];
            if (p == q) continue;
            int delta = 0;
            for (int shift = 0; shift < 32; shift += 8)
                delta = std::max(delta, std::abs(static_cast<int>((p >> shift) & 0xFF) - static_cast<int>((q >> shift) & 0xFF)));
            result.maxDelta = std::max(result.maxDelta, delta);
            if (result.differing++ == 0) {
                result.x0 = result.x1 = x;
                result.y0 = result.y1 = y;
            } else {
                result.x0 = std::min(result.x0, x);
                result.x1 = std::max(result.x1, x);
                result.y0 = std::min(result.y0, y);
                result.y1 = std::max(result.y1, y);
            }
        }
    }
    return result;
}
