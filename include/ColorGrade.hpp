#pragma once
// A whole-screen colour grade, read from Resources/data/display.json:
//   { "colorGrade": { "mode": "noir", "contrast": 0.6, "black": 0.06,
//                     "white": 0.95, "tint": [1.0, 0.98, 0.94], "vignette": 0.3 } }
// "mode": "none" draws the art as it is. The settings and the maths are here
// (no GL, tested headlessly); ColorGradePass draws them.
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

struct ColorGrade {
    enum class Mode { NONE, NOIR };
    Mode mode = Mode::NONE;
    float contrast = 0.6f;   // 0 = plain grayscale, 1 = full S-curve
    float black = 0.06f;     // darkest output level (0..1)
    float white = 0.95f;     // brightest output level (0..1)
    float tint[3] = {1.0f, 1.0f, 1.0f};   // multiplies the gray (a sepia or blue cast)
    float vignette = 0.0f;   // how much the corners darken (0..1)

    // Parses the "colorGrade" object; problems go to `errors` with `where`
    // and the field, and that field keeps its default.
    static ColorGrade Parse(const nlohmann::json& j, const std::string& where, std::vector<std::string>& errors);
    // Loads display.json; a missing file means no grade.
    static ColorGrade Load(const std::string& path, std::vector<std::string>& errors);

    // The gray level (0..1) for an input colour, before tint and vignette;
    // the shader in ColorGradePass does the same.
    float Gray(float r, float g, float b) const;
};
