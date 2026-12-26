#include "ColorGrade.hpp"

#include <algorithm>
#include <fstream>

using json = nlohmann::json;

namespace {
// A number in [lo, hi] at j[key], or the default with an error.
void ReadNumber(const json& j, const char* key, float lo, float hi, float& out, const std::string& where,
                std::vector<std::string>& errors) {
    if (!j.contains(key)) return;
    const json& v = j[key];
    if (!v.is_number() || v.get<double>() < lo || v.get<double>() > hi) {
        errors.push_back(where + "." + key + ": expected a number from " + json(lo).dump() + " to " +
                         json(hi).dump() + ", got " + v.dump());
        return;
    }
    out = v.get<float>();
}
}  // namespace

ColorGrade ColorGrade::Parse(const json& j, const std::string& where, std::vector<std::string>& errors) {
    ColorGrade grade;
    if (!j.is_object()) {
        errors.push_back(where + ": expected an object");
        return grade;
    }
    static const std::vector<std::string> known = {"mode", "contrast", "black", "white", "tint", "vignette"};
    for (const auto& [key, value] : j.items())
        if (std::find(known.begin(), known.end(), key) == known.end())
            errors.push_back(where + ": unknown field \"" + key + "\" (mode, contrast, black, white, tint, vignette)");

    const json mode = j.value("mode", json("none"));
    if (mode == "noir") grade.mode = Mode::NOIR;
    else if (mode != "none") errors.push_back(where + ".mode: expected \"none\" or \"noir\", got " + mode.dump());

    ReadNumber(j, "contrast", 0, 1, grade.contrast, where, errors);
    ReadNumber(j, "black", 0, 1, grade.black, where, errors);
    ReadNumber(j, "white", 0, 1, grade.white, where, errors);
    ReadNumber(j, "vignette", 0, 1, grade.vignette, where, errors);
    if (grade.black >= grade.white) {
        errors.push_back(where + ": black must be below white");
        grade.black = 0.0f;
        grade.white = 1.0f;
    }
    if (j.contains("tint")) {
        const json& t = j["tint"];
        bool ok = t.is_array() && t.size() == 3;
        for (size_t i = 0; ok && i < 3; ++i) ok = t[i].is_number() && t[i].get<double>() >= 0 && t[i].get<double>() <= 1;
        if (!ok) errors.push_back(where + ".tint: expected [r, g, b] with each from 0 to 1, got " + t.dump());
        else for (int i = 0; i < 3; ++i) grade.tint[i] = t[i].get<float>();
    }
    return grade;
}

ColorGrade ColorGrade::Load(const std::string& path, std::vector<std::string>& errors) {
    std::ifstream file(path);
    if (!file.is_open()) return {};
    try {
        const json j = json::parse(file);
        if (!j.is_object()) errors.push_back("display.json: expected an object");
        if (!j.contains("colorGrade")) return {};
        return Parse(j["colorGrade"], "display.json: colorGrade", errors);
    } catch (const json::exception& e) {
        errors.push_back(std::string("display.json: ") + e.what());
        return {};
    }
}

float ColorGrade::Gray(float r, float g, float b) const {
    float v = std::clamp(0.299f * r + 0.587f * g + 0.114f * b, 0.0f, 1.0f);
    const float s = v * v * (3.0f - 2.0f * v);   // smoothstep: deeper shadows, brighter lights
    v = v + (s - v) * contrast;
    return black + (white - black) * v;
}
