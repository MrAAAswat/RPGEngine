#include "PlayFromHere.hpp"

#include "MapPreview.hpp"
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace PlayFromHere {

namespace {
std::string Cell(const PlayStart& start) { return std::to_string(start.x) + "," + std::to_string(start.y); }
}  // namespace

std::string Script(const PlayStart& start, Ending ending) {
    json moment = json::array();
    for (const auto& flag : start.flags) moment.push_back({{"set_flag", flag}});
    for (const auto& [item, count] : start.items) moment.push_back({{"give_item", {{"item", item}, {"count", count}}}});
    moment.push_back({{"warp", start.map + " " + std::to_string(start.x) + " " + std::to_string(start.y)}});

    std::string s;
    s += "# Play from here: " + start.map + " " + Cell(start) + ", ";
    s += start.flags.empty() && start.items.empty() ? std::string("at the start of the story") : "at a moment of the story";
    s += ".\n# Written by the map viewer (PlayFromHere::Script); a new game, so no save is touched.\n";
    s += "wait_until state TITLE max 600\n";
    s += "press Z                     # New game (the run's user folder has no saves)\n";
    s += "wait_until state OVERWORLD max 600\n";
    s += "do " + moment.dump() + "\n";
    if (ending == Ending::PLAY) {
        s += "play\n";
        return s;
    }
    s += "wait 2                      # (arriving may start the map's triggers, as walking in does)\n";
    s += "expect map " + start.map + "\n";
    s += "expect x " + std::to_string(start.x) + "\n";
    s += "expect y " + std::to_string(start.y) + "\n";
    for (const auto& flag : start.flags) s += "expect flags." + flag + " true\n";
    for (const auto& [item, count] : start.items) s += "expect items." + item + " " + std::to_string(count) + "\n";
    s += "dump here\n";
    return s;
}

std::string Problem(const PlayStart& start, const Scene& scene) {
    const std::string at = start.map + " " + Cell(start);
    if (start.map.rfind("GENERATED_", 0) == 0) return start.map + " is made anew each time the player goes in";
    if (!scene.readable) return start.map + " can't be read now; fix its CSV first";
    if (start.x < 0 || start.y < 0 || start.x >= scene.w || start.y >= scene.h) return at + " is outside the map";
    const size_t cell = static_cast<size_t>(start.y) * scene.w + start.x;
    if (cell < scene.blocked.size() && scene.blocked[cell])
        return "the player can't stand on " + at + " (a wall, a solid prop, an item or a person who is always there)";
    for (const auto& marker : scene.markers)
        if (marker.kind == Marker::WARP_FROM && marker.x == start.x && marker.y == start.y)
            return at + " is a door to " + marker.text + "; start next to it";
    return "";
}

std::string FileName(const PlayStart& start) {
    return start.map + "_" + std::to_string(start.x) + "_" + std::to_string(start.y) + ".play";
}

}  // namespace PlayFromHere
