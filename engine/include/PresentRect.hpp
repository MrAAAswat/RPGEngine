#pragma once
// Where the game's fixed-size picture (the virtual screen, 1280x720) goes in a
// window of any size (pure). Two ways to scale it:
//   INTEGER  the largest whole multiple that fits, never below 1x (a smaller
//            window shows the middle of the picture); black bars around it.
//            Every pixel of the picture is the same number of screen pixels.
//   FIT      as large as fits, keeping its shape: bars on two sides only.
// The picture is centred. Coordinates are from the window's top left corner.
#include <string>

enum class ScaleMode { INTEGER, FIT };

struct PresentRect {
    int x = 0, y = 0, width = 0, height = 0;

    static PresentRect For(int windowWidth, int windowHeight, int virtualWidth, int virtualHeight, ScaleMode mode);
    // The largest whole scale at which the picture fits in `availW` x `availH`; at least 1.
    static int WholeScale(int availWidth, int availHeight, int virtualWidth, int virtualHeight);
    // The same rectangle with y counted from the bottom (OpenGL's way).
    int BottomY(int windowHeight) const { return windowHeight - y - height; }
    bool operator==(const PresentRect& o) const {
        return x == o.x && y == o.y && width == o.width && height == o.height;
    }
};

// "integer" / "fit"; false for anything else.
bool ParseScaleMode(const std::string& text, ScaleMode& mode);
const char* ScaleModeName(ScaleMode mode);
