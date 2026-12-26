// The map commands (--map-image, --map-palette) and the image checks behind
// them and --check. Declared in ContentTools.hpp.
#include "ColorGrade.hpp"
#include "ContentTools.hpp"
#include "FallbackImages.hpp"
#include "MapCatalog.hpp"
#include "MapChecks.hpp"
#include "MapPreview.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <ostream>
#include <set>
#include <tuple>

namespace fs = std::filesystem;

namespace ContentTools {
namespace {

std::string FileName(const std::string& path) { return fs::u8path(path).filename().u8string(); }

std::string Plural(size_t n, const std::string& noun) {
    return std::to_string(n) + " " + noun + (n == 1 ? "" : "s");
}

struct ImageProblem {
    const CatalogEntry* entry;
    std::string text;   // "prop 7: textures[0] "Box.png": grayscale PNG..."
};

std::vector<ImageProblem> FindImageProblems(const MapCatalog& catalog, ImageSource& images) {
    std::vector<ImageProblem> found;
    auto exists = [](const LoadedImage& img) { return !img.missing; };   // as NPC::FileExists: a corrupt file exists
    for (const auto& e : catalog.Entries()) {
        const std::string noun = e.kind == EntryKind::TILE  ? "tile"
                                 : e.kind == EntryKind::NPC ? "NPC"
                                 : e.kind == EntryKind::ITEM ? "item"
                                                             : "prop";
        const std::string where = noun + " " + std::to_string(e.id) + ": ";
        if (e.kind == EntryKind::NPC) {
            if (!e.npcVisible || e.images.empty()) continue;   // NPC::LoadSprites loads nothing
            // Its walk cycles: base, 2 and 3 in four directions, as far as they exist.
            for (const auto& look : e.images) {
                bool any = false;
                for (const char* direction : {"_Down", "_Up", "_Left", "_Right"}) {
                    const std::string base = look + direction;
                    if (!exists(images.Load(base + ".png"))) continue;
                    any = true;
                    for (const char* frame : {".png", "2.png", "3.png"}) {
                        const LoadedImage& img = images.Load(base + frame);
                        if (exists(img) && !img.problem.empty())
                            found.push_back({&e, where + "texture \"" + FileName(base + frame) + "\": " + img.problem});
                    }
                }
                if (!any) found.push_back({&e, where + "no sprite for texture \"" + FileName(look) + "\" (the game draws Grant)"});
            }
            continue;
        }
        for (size_t i = 0; i < e.images.size(); ++i) {
            const LoadedImage& img = images.Load(e.images[i]);
            if (img.problem.empty()) continue;
            const std::string field = e.kind == EntryKind::PROP ? "textures[" + std::to_string(i) + "]" : "texture";
            found.push_back({&e, where + field + " \"" + FileName(e.images[i]) + "\": " + img.problem});
        }
    }
    return found;
}

// What both commands start from: the data, the grade, and where messages go.
class Session {
public:
    Session(const std::string& root, std::ostream& out)
        : out(out), images(root.empty() ? ResourcePaths::Root() : root), m_Cwd(fs::current_path().generic_u8string()) {
        std::vector<std::string> errors, gradeErrors, warpErrors;
        catalog = MapCatalog::Load(root.empty() ? ResourcePaths::Root() : root, errors);
        grade = ColorGrade::Load(catalog.root + "/data/display.json", gradeErrors);
        warps = ReadWarps(catalog.root, &warpErrors);
        for (const auto& e : errors) Print(Locate(e, catalog.root + "/data"));
        for (const auto& e : gradeErrors) Print(Locate(e, catalog.root + "/data"));
        for (const auto& e : warpErrors) Print(Locate(e, catalog.root + "/maps"));
    }

    // Each problem once, however many maps have it.
    void Print(const Diagnostic& d) {
        const std::string line = d.Format(m_Cwd);
        if (!m_Printed.insert(line).second) return;
        failed |= d.error;
        out << line << '\n';
    }

    bool Save(const Rgba& img, const std::string& path, const char* tool) {
        std::error_code ec;
        const fs::path folder = fs::u8path(path).parent_path();
        if (!folder.empty()) fs::create_directories(folder, ec);
        std::string error;
        if (PngIO::SavePng(img, path, error)) return true;
        failed = true;
        out << tool << ": " << error << '\n';
        return false;
    }

    void WritePalette(const std::string& path, const RenderOptions& options) {
        for (const auto& p : FindImageProblems(catalog, images)) Print({p.entry->file, p.entry->line, p.entry->col, true, p.text});
        std::string summary;
        const Rgba img = MapPreview::RenderPalette(catalog, images, grade, options, summary);
        if (Save(img, path, "map-palette"))
            out << "map-palette: " << summary << " -> " << path << " (" << img.w << 'x' << img.h << ")\n";
    }

    // The palette beside the maps, redrawn when the data or any image it shows is newer.
    void RefreshPalette(const std::string& path) {
        std::vector<std::string> sources;
        for (const char* file : {"tiles", "props", "npcs", "items", "display"})
            sources.push_back(catalog.root + "/data/" + file + ".json");
        for (const auto& e : catalog.Entries()) {
            if (e.kind != EntryKind::NPC) sources.insert(sources.end(), e.images.begin(), e.images.end());
            else if (!e.images.empty())
                for (const char* direction : {"_Down.png", "_Up.png", "_Left.png", "_Right.png"})
                    sources.push_back(e.images[0] + direction);
        }
        std::error_code ec;
        const auto written = fs::last_write_time(fs::u8path(path), ec);
        if (!ec && written >= PngIO::NewestMtime(sources)) return;
        RenderOptions options;
        options.scale = 2;
        WritePalette(path, options);
    }

    std::ostream& out;
    MapCatalog catalog;
    ColorGrade grade;
    std::vector<Warp> warps;
    FallbackImages images;   // the game's, then those assets-from.txt's folder has
    bool failed = false;

private:
    std::string m_Cwd;
    std::set<std::string> m_Printed;
};

RenderOptions Options(const ParsedArgs& args, int defaultScale) {
    RenderOptions o;
    const auto scale = args.flags.find("--scale");
    o.scale = scale == args.flags.end() ? defaultScale : std::stoi(scale->second);
    o.plain = args.flags.count("--plain") > 0;
    o.grade = args.flags.count("--no-grade") == 0;
    if (const auto cell = args.flags.find("--camera"); cell != args.flags.end())
        std::tie(o.camera.x, o.camera.y) = ParseCell(cell->second);
    return o;
}

}  // namespace

Diagnostic Locate(const std::string& message, const std::string& folder) {
    Diagnostic d{folder + "/", 1, 1, true, message};
    const size_t colon = message.find(':');
    if (colon == std::string::npos) return d;
    d.file += message.substr(0, colon);
    size_t end = colon + 1;
    while (end < message.size() && message[end] >= '0' && message[end] <= '9') ++end;
    if (end > colon + 1 && end < message.size() && message[end] == ':') d.line = std::stoi(message.substr(colon + 1, end - colon - 1));
    else end = colon;
    d.text = message.substr(std::min(message.find_first_not_of(' ', end + 1), message.size()));
    return d;
}

std::vector<std::string> CheckImages(const MapCatalog& catalog, ImageSource& images) {
    std::vector<std::string> errors;
    for (const auto& p : FindImageProblems(catalog, images)) errors.push_back(FileName(p.entry->file) + ": " + p.text);
    return errors;
}

std::vector<std::string> CheckWarnings(const MapCatalog& catalog, ImageSource& images) {
    std::vector<std::string> warnings;
    for (const auto& e : catalog.Entries()) {
        if (e.kind != EntryKind::PROP || e.images.empty()) continue;
        const LoadedImage& img = images.Load(e.images[0]);
        if (!img.ok) continue;
        const std::string w = MapPreview::TallPropWarning(e, MapLayout::Place(e, 0, 0, img.rgba.w, img.rgba.h));
        if (!w.empty()) warnings.push_back("props.json: " + w);
    }
    const auto warps = ReadWarps(catalog.root, nullptr);
    MapChecks::MapSet maps(catalog);
    std::set<std::string> seen;   // a warp is seen from both of its maps
    for (const auto& map : maps.Names()) {
        auto found = MapChecks::Warnings(map, warps, maps);
        for (auto& d : MapChecks::Unreached(map, warps, maps))
            if (!d.error) found.push_back(std::move(d));
        for (const auto& d : found) {
            const std::string line = FileName(d.file) + ":" + std::to_string(d.line) + ": " + d.text;
            if (seen.insert(line).second) warnings.push_back(line);
        }
    }
    return warnings;
}

namespace {
// The map name a target would stand for, whether or not there is such a map.
std::string TargetBaseName(const std::string& target) {
    std::string name = target.substr(target.find_last_of("/\\") + 1);   // npos + 1 = 0
    for (const std::string suffix : {"_ground.csv", "_props.csv", ".png"}) {
        if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        name.resize(name.size() - suffix.size());
        break;
    }
    return name;
}
}  // namespace

std::string MapTargetName(const std::string& target, const std::vector<std::string>& mapNames) {
    const std::string name = TargetBaseName(target);
    return std::find(mapNames.begin(), mapNames.end(), name) == mapNames.end() ? "" : name;
}

std::string NotAMap(const std::string& target, const std::vector<std::string>& mapNames) {
    const std::string name = TargetBaseName(target);
    if (const std::string closest = ClosestName(name, mapNames); !closest.empty())
        return "there is no map \"" + name + "\"; did you mean \"" + closest + "\"?";
    return "\"" + target + "\" is not a map; open a Resources/maps/<Name>_ground.csv or _props.csv";
}

std::string ClosestName(const std::string& name, const std::vector<std::string>& names, size_t maxWrong) {
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    // Letters to add, drop or change (Levenshtein).
    auto distance = [](const std::string& a, const std::string& b) {
        std::vector<size_t> row(b.size() + 1);
        for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
        for (size_t i = 1; i <= a.size(); ++i) {
            size_t diagonal = row[0];
            row[0] = i;
            for (size_t j = 1; j <= b.size(); ++j) {
                const size_t change = diagonal + (a[i - 1] != b[j - 1]);
                diagonal = row[j];
                row[j] = std::min({row[j] + 1, row[j - 1] + 1, change});
            }
        }
        return row[b.size()];
    };
    std::string closest;
    // By default a third of the letters may be wrong.
    size_t best = (maxWrong ? maxWrong : std::max<size_t>(name.size() / 3, 1)) + 1;
    for (const auto& candidate : names) {
        const size_t d = distance(lower(name), lower(candidate));
        if (d >= best || d >= name.size()) continue;
        best = d;
        closest = candidate;
    }
    return closest;
}

int MapImageCommand(const ParsedArgs& args, std::ostream& out, const std::string& root) {
    const std::string target = args.positional.empty() ? "" : args.positional[0];
    const auto names = MapNames(root.empty() ? ResourcePaths::Root() : root);
    const bool all = target == "all";
    std::vector<std::string> maps;
    if (all) maps = names;
    else if (const std::string name = MapTargetName(target, names); !name.empty()) maps = {name};
    else {
        out << "map-image: " << NotAMap(target, names) << '\n';
        // VS Code's build shortcut can run this task on a source file.
        if (ClosestName(TargetBaseName(target), names).empty()) out << "(to build the game, use: cmake --build build -j4)\n";
        return 2;
    }

    const auto outFlag = args.flags.find("--out");
    const bool custom = outFlag != args.flags.end();
    const std::string folder = all && custom ? fs::u8path(outFlag->second).generic_u8string() : "mapview";
    const RenderOptions options = Options(args, 1);
    Session session(root, out);
    for (const auto& map : maps) {
        if (all && map.rfind("GENERATED_", 0) == 0) {
            out << "map-image: skipped " << map << " (made by MapGenerator when you enter it)\n";
            continue;
        }
        const auto start = std::chrono::steady_clock::now();
        const Scene scene = MapPreview::Build(map, session.catalog, session.images, session.warps);
        size_t errors = 0;
        for (const auto& d : scene.diagnostics) {
            errors += d.error;
            session.Print(d);
        }
        const std::string path = custom && !all ? fs::u8path(outFlag->second).generic_u8string() : folder + "/" + map + ".png";
        const Rgba img = MapPreview::Render(scene, session.catalog, session.images, session.grade, options);
        if (!session.Save(img, path, "map-image")) continue;
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
        out << "map-image: " << map << ' ' << scene.w << 'x' << scene.h << " -> " << path << " (" << img.w << 'x' << img.h
            << ", " << Plural(errors, "error") << ", " << Plural(scene.diagnostics.size() - errors, "warning") << ", "
            << ms.count() << " ms)\n";
        if (options.camera.x >= 0)
            out << "map-image: with the player at " << options.camera.x << ',' << options.camera.y << ", the screen shows "
                << MapPreview::CameraCells(scene, options.camera.x, options.camera.y) << '\n';
    }
    if (all || !custom) session.RefreshPalette(folder + "/palette.png");
    out.flush();
    return session.failed ? 1 : 0;
}

int MapPaletteCommand(const ParsedArgs& args, std::ostream& out, const std::string& root) {
    const auto outFlag = args.flags.find("--out");
    Session session(root, out);
    session.WritePalette(outFlag == args.flags.end() ? "mapview/palette.png" : fs::u8path(outFlag->second).generic_u8string(),
                         Options(args, 2));
    out.flush();
    return session.failed ? 1 : 0;
}

}  // namespace ContentTools
