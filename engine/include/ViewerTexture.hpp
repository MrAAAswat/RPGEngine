#pragma once
// A picture on the graphics card, for the map viewer's lists and forms.
#include "Raster.hpp"

struct ViewerTexture {
    unsigned int id = 0;   // 0: no picture
    int w = 0, h = 0;
    static ViewerTexture Make(const Rgba& image);
    void Free();
};
