#include "PresentRect.hpp"

#include <algorithm>

int PresentRect::WholeScale(int availWidth, int availHeight, int virtualWidth, int virtualHeight) {
    if (virtualWidth <= 0 || virtualHeight <= 0) return 1;
    return std::max(1, std::min(availWidth / virtualWidth, availHeight / virtualHeight));
}

PresentRect PresentRect::For(int windowWidth, int windowHeight, int virtualWidth, int virtualHeight, ScaleMode mode) {
    PresentRect r;
    if (virtualWidth <= 0 || virtualHeight <= 0 || windowWidth <= 0 || windowHeight <= 0) return r;
    if (mode == ScaleMode::INTEGER) {
        const int scale = WholeScale(windowWidth, windowHeight, virtualWidth, virtualHeight);
        r.width = virtualWidth * scale;
        r.height = virtualHeight * scale;
    } else {
        // The side that limits fills the window; the other keeps the shape (rounded).
        const long long byWidth = static_cast<long long>(windowWidth) * virtualHeight;
        const long long byHeight = static_cast<long long>(windowHeight) * virtualWidth;
        if (byWidth <= byHeight) {
            r.width = windowWidth;
            r.height = static_cast<int>((byWidth + virtualWidth / 2) / virtualWidth);
        } else {
            r.height = windowHeight;
            r.width = static_cast<int>((byHeight + virtualHeight / 2) / virtualHeight);
        }
    }
    r.x = (windowWidth - r.width) / 2;   // negative when the picture is larger: its middle shows
    r.y = (windowHeight - r.height) / 2;
    return r;
}

bool ParseScaleMode(const std::string& text, ScaleMode& mode) {
    if (text == "integer") mode = ScaleMode::INTEGER;
    else if (text == "fit") mode = ScaleMode::FIT;
    else return false;
    return true;
}

const char* ScaleModeName(ScaleMode mode) { return mode == ScaleMode::INTEGER ? "integer" : "fit"; }
