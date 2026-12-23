// --compare-dumps: the PNG dumps of two play-script runs, picture by picture.
#include "ContentTools.hpp"
#include "ImageDiff.hpp"
#include "PngIO.hpp"

#include <filesystem>
#include <set>

namespace fs = std::filesystem;

namespace {

// The PNGs under `dir`, by their path relative to it ("first_case/talking.png").
std::set<std::string> Pngs(const fs::path& dir) {
    std::set<std::string> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != ".png") continue;
        files.insert(it->path().lexically_relative(dir).generic_u8string());
    }
    return files;
}

}  // namespace

int ContentTools::CompareDumps(const std::string& before, const std::string& after, long maxPixels, std::ostream& out) {
    const fs::path a = fs::u8path(before), b = fs::u8path(after);
    std::error_code ec;
    for (const fs::path& dir : {a, b}) {
        if (!fs::is_directory(dir, ec)) {
            out << "--compare-dumps: no folder " << dir.generic_u8string() << '\n';
            return 2;
        }
    }
    const std::set<std::string> first = Pngs(a), second = Pngs(b);
    int problems = 0, same = 0, within = 0;
    PngIO images;
    for (const auto& name : first) {
        if (!second.count(name)) {
            out << name << ": only in " << before << '\n';
            ++problems;
            continue;
        }
        const LoadedImage& one = images.Load((a / fs::u8path(name)).u8string());
        const Rgba left = one.rgba;   // the next Load may replace the cached one
        const bool leftOk = one.ok;
        const LoadedImage& two = images.Load((b / fs::u8path(name)).u8string());
        if (!leftOk || !two.ok) {
            out << name << ": can't be read\n";
            ++problems;
            continue;
        }
        const ImageDiffResult d = ImageDiff::Compare(left, two.rgba);
        if (!d.error.empty()) {
            out << name << ": " << d.error << '\n';
            ++problems;
        } else if (d.differing == 0) {
            ++same;
        } else {
            const bool over = d.differing > maxPixels;
            out << name << ": " << d.differing << " pixel(s) differ, by up to " << d.maxDelta << ", in " << d.x0 << ','
                << d.y0 << " to " << d.x1 << ',' << d.y1 << (over ? "" : " (allowed)") << '\n';
            if (over) ++problems;
            else ++within;
        }
    }
    for (const auto& name : second)
        if (!first.count(name)) {
            out << name << ": only in " << after << '\n';
            ++problems;
        }
    out << (problems == 0 ? "SAME" : "DIFFERENT") << ": " << same << " identical, " << within << " within "
        << maxPixels << " pixel(s), " << problems << " problem(s)\n";
    return problems == 0 ? 0 : 1;
}

int ContentTools::CompareDumpsCommand(const ParsedArgs& args, std::ostream& out) {
    const auto it = args.flags.find("--max-pixels");
    const long maxPixels = it == args.flags.end() ? 0 : std::stol(it->second);
    return CompareDumps(args.positional[0], args.positional[1], maxPixels, out);
}
