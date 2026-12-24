#include "EditorBench.hpp"

#include "MapEditor.hpp"
#include "MapGrid.hpp"
#include "MapViewerModel.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace EditorBench {

namespace {
using Clock = std::chrono::steady_clock;
double Ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

std::string Number(double ms) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f", ms);
    return text;
}

// The temporary copy, removed when the bench ends.
struct Copy {
    fs::path dir;
    ~Copy() {
        std::error_code ec;
        if (!dir.empty()) fs::remove_all(dir, ec);
    }
};
}  // namespace

double Percentile(std::vector<double> times, double p) {
    if (times.empty()) return 0;
    std::sort(times.begin(), times.end());
    const double rank = std::ceil(std::clamp(p, 0.0, 1.0) * static_cast<double>(times.size()));
    const size_t index = rank < 1 ? 0 : static_cast<size_t>(rank) - 1;
    return times[std::min(index, times.size() - 1)];
}

BenchResult Run(const std::string& resourceRoot, const std::string& map, int rounds) {
    BenchResult result;
    result.map = map;
    Copy copy;
    std::error_code ec;
    copy.dir = fs::temp_directory_path(ec) / ("rpgengine_bench_" + std::to_string(Clock::now().time_since_epoch().count()));
    const fs::path root = copy.dir / "Resources";
    for (const char* folder : {"data", "maps"}) {
        fs::create_directories(root / folder, ec);
        fs::copy(fs::u8path(resourceRoot) / folder, root / folder, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) {
            result.error = "can't copy " + std::string(folder) + "/ to " + root.u8string() + ": " + ec.message();
            return result;
        }
    }
    // The images stay where they are (FallbackImages reads them from there).
    std::ofstream(root / "assets-from.txt") << fs::absolute(fs::u8path(resourceRoot)).generic_u8string() << "\n";

    MapViewerModel model(root.generic_u8string(), (copy.dir / "mapview").generic_u8string());
    model.options.legend = false;   // as the viewer has them while editing
    model.options.walls = true;
    if (!model.Open(map)) {
        result.error = model.statusLine;
        return result;
    }
    const Scene& scene = model.CurrentScene();
    result.sceneW = scene.w;
    result.sceneH = scene.h;
    result.sprites = scene.sprites.size();
    result.pictureW = model.Picture().w;
    result.pictureH = model.Picture().h;
    for (int y = 1; y < scene.h && result.cellX < 0; ++y)
        for (int x = 1; x < scene.w && result.cellX < 0; ++x)
            if (MapGrid::CellAt(scene.props, x, y, 0) == -1 && !scene.blocked[static_cast<size_t>(y) * scene.w + x]) {
                result.cellX = x;
                result.cellY = y;
            }
    if (result.cellX < 0) {
        result.error = map + " has no empty cell to put a wall on";
        return result;
    }
    const std::string why = model.WhyNotEditable();
    if (!why.empty()) {
        result.error = why;
        return result;
    }
    model.TakeRedrawn();
    auto wall = [&] { return MapEditor::PaintWalls(model.CurrentScene(), {{result.cellX, result.cellY}}); };
    for (int i = 0; i < rounds; ++i) {
        const MapEdit edit = wall();
        auto a = Clock::now();
        const bool done = model.Do(edit);
        auto b = Clock::now();
        if (!done) {
            result.error = "the edit wasn't made: " + model.statusLine;
            return result;
        }
        result.doMs.push_back(Ms(a, b));
        result.partDo += model.TakeRedrawn().has_value();
        a = Clock::now();
        const bool undone = model.Undo();
        b = Clock::now();
        if (!undone) {
            result.error = "the edit wasn't undone: " + model.statusLine;
            return result;
        }
        result.undoMs.push_back(Ms(a, b));
        result.partUndo += model.TakeRedrawn().has_value();
    }
    if (!model.Do(wall())) {
        result.error = "the edit wasn't made: " + model.statusLine;
        return result;
    }
    const Rgba picture = model.Picture();
    model.Redraw();
    const Rgba& whole = model.Picture();
    result.checked = true;
    if (picture.w != whole.w || picture.h != whole.h) result.pixelsDiffer = std::max(picture.px.size(), whole.px.size());
    else
        for (size_t i = 0; i < picture.px.size(); ++i) result.pixelsDiffer += picture.px[i] != whole.px[i];
    return result;
}

std::string Report(const BenchResult& r) {
    std::ostringstream out;
    out << r.map << " (" << r.sceneW << "x" << r.sceneH << " cells, " << r.sprites << " sprites, picture " << r.pictureW << "x"
        << r.pictureH << ", wall at " << r.cellX << "," << r.cellY << "), " << r.doMs.size() << " rounds:";
    for (const auto& [name, times] : {std::pair{"Do", &r.doMs}, std::pair{"Undo", &r.undoMs}}) {
        if (times->empty()) continue;
        out << "\n  " << name << ": median " << Number(Percentile(*times, 0.5)) << " p95 " << Number(Percentile(*times, 0.95))
            << " max " << Number(*std::max_element(times->begin(), times->end())) << " ms";
    }
    if (!r.doMs.empty())
        out << "\n  drawn again: only the part that changed in " << r.partDo << " of " << r.doMs.size() << " edits and "
            << r.partUndo << " of " << r.undoMs.size() << " undos";
    if (r.checked)
        out << "\n  " << (r.pixelsDiffer == 0 ? "the picture is the same as one drawn whole"
                                                : "error: the picture differs from one drawn whole in " +
                                                      std::to_string(r.pixelsDiffer) + " pixels");
    return out.str();
}

}  // namespace EditorBench
