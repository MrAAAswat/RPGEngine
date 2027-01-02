#include "MapViewerModel.hpp"

#include "DialogueEditor.hpp"
#include "Fields.hpp"
#include "FriendlyErrors.hpp"
#include "GameEditor.hpp"
#include "JsonEdit.hpp"
#include "NpcEditor.hpp"
#include "RuleForm.hpp"
#include "StoryEditor.hpp"

#include "GameConfig.hpp"
#include "MapChecks.hpp"
#include "PlayFromHere.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <ctime>
#include <fstream>
#include <set>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

const char* const DATA_FILES[] = {"tiles.json", "props.json", "npcs.json", "items.json"};

std::string FileName(const std::string& path) { return fs::u8path(path).filename().u8string(); }

// Files being saved can be read half-written.
bool IsWholeJson(const std::string& path) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    return in && nlohmann::json::accept(in);
}

// "y 1: x 2-3, 5; y 2: x 3" for cells sorted row by row; long lists are cut.
std::string CellRanges(const std::vector<glm::ivec2>& cells) {
    constexpr int MAX_ROWS = 6;
    std::ostringstream out;
    int rows = 0;
    for (size_t i = 0, end; i < cells.size(); i = end + 1) {
        const bool newRow = i == 0 || cells[i].y != cells[i - 1].y;
        if (newRow && rows++ == MAX_ROWS) {
            out << "; and " << cells.size() - i << " more";
            break;
        }
        for (end = i; end + 1 < cells.size() && cells[end + 1] == cells[end] + glm::ivec2(1, 0);) ++end;
        if (newRow) out << (i == 0 ? "" : "; ") << "y " << cells[i].y << ": x ";
        else out << ", ";
        out << cells[i].x;
        if (end > i) out << '-' << cells[end].x;
    }
    return out.str();
}

}  // namespace

MapViewerModel::MapViewerModel(std::string resourceRoot, std::string mapviewDir)
    : m_Root(std::move(resourceRoot)), m_Dir(std::move(mapviewDir)), m_Images(m_Root), m_Journal(m_Dir + "/backup") {
    std::error_code ec;
    m_BuildCopy = fs::exists(fs::u8path(m_Root) / ".copied-by-build", ec);
    m_HasGame = GameFile::Exists(m_Root);
}

std::vector<std::string> MapViewerModel::Maps() const {
    std::vector<std::string> maps;
    for (const auto& name : ContentTools::MapNames(m_Root))
        if (name.rfind("GENERATED_", 0) != 0) maps.push_back(name);
    return maps;
}

bool MapViewerModel::Open(const std::string& map) {
    const auto maps = Maps();   // read again: the map may be new
    if (std::find(maps.begin(), maps.end(), map) == maps.end()) {
        statusLine = "there is no map \"" + map + "\"";
        return false;
    }
    m_Map = map;
    m_Shift = {0, 0};
    m_Scene = Scene{};   // another map's picture must not stay up as "the last good one"
    m_Picture = Rgba{};
    m_RedrawnAll = true;
    Rebuild();
    statusLine = "opened " + map;
    return true;
}

std::vector<std::string> MapViewerModel::Dependencies() const {
    std::set<std::string> files = {m_Root + "/maps/" + m_Map + "_ground.csv", m_Root + "/maps/" + m_Map + "_props.csv",
                                   m_Root + "/maps/connections.txt", m_Root + "/data/display.json"};
    for (const char* file : DATA_FILES) files.insert(m_Root + "/data/" + file);
    for (const char* file : {"triggers.json", "dialogues.json", "zones.json", "bgm_mapping.json"})   // for the checks
        files.insert(m_Root + "/data/" + file);
    for (const auto& map : m_Scene.neighbours)   // the warps between them are checked
        for (const char* layer : {"_ground.csv", "_props.csv"}) files.insert(m_Root + "/maps/" + map + layer);
    if (m_HasGame) {   // and where a new game starts
        files.insert(GameFile::PathIn(m_Root));
        if (!m_GameFile.start.map.empty())
            for (const char* layer : {"_ground.csv", "_props.csv"}) files.insert(m_Root + "/maps/" + m_GameFile.start.map + layer);
    }
    // Every image the picture shows, and every one the build looked for: an NPC
    // shown as Grant is drawn again when its own sprite appears.
    files.insert(m_Scene.images.begin(), m_Scene.images.end());
    return {files.begin(), files.end()};
}

MapViewerModel::FileTimes MapViewerModel::ReadTimes(const std::vector<std::string>& files) const {
    FileTimes times;
    for (const auto& file : files) {
        std::error_code ec;
        const auto t = fs::last_write_time(fs::u8path(file), ec);
        times[file] = ec ? fs::file_time_type::min() : t;   // missing
    }
    return times;
}

std::vector<std::string> MapViewerModel::DataInputs() const {
    std::vector<std::string> files = {m_Root + "/maps/connections.txt", m_Root + "/data/display.json"};
    for (const char* file : DATA_FILES) files.push_back(m_Root + "/data/" + file);
    return files;
}

std::vector<Diagnostic> MapViewerModel::ReadGame() {
    std::vector<Diagnostic> problems;
    if (!m_HasGame) return problems;
    const std::string path = GameFile::PathIn(m_Root);
    std::vector<std::string> errors;
    GameFile game = GameFile::Load(m_Root, errors);
    if (std::any_of(errors.begin(), errors.end(), [](const std::string& e) { return e.rfind("game.json: start", 0) == 0; }))
        game.start = {};   // half a start is none: 0 for a wrong x would be a cell nobody chose
    std::string text;
    SafeFile::Read(path, text);
    m_GameBroken = GameEditor::WhyBroken(text);
    if (m_GameBroken.empty()) m_GameFile = game;   // else what it said before: nothing else changes on half a file
    for (const auto& error : errors) {
        Diagnostic d = ContentTools::Locate(error, m_Root + "/data");
        // "start.x: must be ..." is at that field, or at the one it should be in.
        std::string field = "/" + d.text.substr(0, d.text.find(':'));
        std::replace(field.begin(), field.end(), '.', '/');
        for (; m_GameBroken.empty() && !field.empty(); field.resize(field.rfind('/')))
            if (const auto at = JsonEdit::LocatePointer(text, field)) {
                d.line = at->line;
                d.col = at->col;
                break;
            }
        if (const size_t at = d.text.find("at line "); !m_GameBroken.empty() && at != std::string::npos)   // the JSON reader's words
            std::sscanf(d.text.c_str() + at, "at line %d, column %d", &d.line, &d.col);
        problems.push_back(std::move(d));
    }
    return problems;
}

void MapViewerModel::Rebuild() {
    ++m_Generation;
    m_Covers.clear();
    const FileTimes drawnFrom = m_Times;   // the files as they were when the picture was drawn
    // Times are taken before reading, so a save during the rebuild is noticed next time.
    m_Times = ReadTimes(Dependencies());

    // The data files are read again only if one of them changed since they were last read.
    // Their bytes are compared, not their times: two saves in one tick of the clock have the same time.
    FileBytes dataBytes;
    for (const auto& file : DataInputs()) {
        std::string bytes;
        dataBytes[file] = SafeFile::Read(file, bytes) ? std::optional<std::string>(std::move(bytes)) : std::nullopt;
    }
    const bool sameData = m_HaveData && dataBytes == m_DataBytes;
    const std::string display = m_Root + "/data/display.json";
    const bool sameGrade = m_HaveData && dataBytes[display] == m_DataBytes[display];
    std::string broken;
    MapCatalog loaded;
    ColorGrade loadedGrade;
    std::vector<ContentTools::Warp> loadedWarps;
    std::vector<Diagnostic> dataProblems;
    std::unique_ptr<MapChecks::MapSet> fresh;
    if (sameData) {
        broken = m_DataBroken;
        dataProblems = m_DataProblems;
        m_MapSet->Refresh();
    } else {
        for (const char* file : DATA_FILES)
            if (broken.empty() && !IsWholeJson(m_Root + "/data/" + file)) broken = file;
        std::vector<std::string> dataErrors, warpErrors;
        loaded = MapCatalog::Load(m_Root, dataErrors);
        loadedGrade = ColorGrade::Load(display, dataErrors);
        loadedWarps = ContentTools::ReadWarps(m_Root, &warpErrors);
        for (const auto& e : dataErrors) dataProblems.push_back(ContentTools::Locate(e, m_Root + "/data"));
        for (const auto& e : warpErrors) dataProblems.push_back(ContentTools::Locate(e, m_Root + "/maps"));
        fresh = std::make_unique<MapChecks::MapSet>(loaded);
    }
    const MapCatalog& catalog = sameData ? m_Catalog : loaded;
    const std::vector<ContentTools::Warp>& warps = sameData ? m_Warps : loadedWarps;
    MapChecks::MapSet& maps = sameData ? *m_MapSet : *fresh;
    std::vector<Diagnostic> gameProblems = ReadGame();
    if (m_HasGame) maps.SetStart(m_GameFile.start);   // the checks walk from there
    Scene scene = MapPreview::Build(m_Map, catalog, m_Images, warps, m_Holds, &maps);
    if (m_HasGame && m_GameBroken.empty())
        for (Diagnostic& d : MapChecks::StartErrors(maps)) {
            if (const StartPosition& at = m_GameFile.start; at.map == m_Map && at.x >= 0 && at.y >= 0 && at.x < scene.w && at.y < scene.h) {
                d.x = at.x;   // marked there
                d.y = at.y;
            }
            gameProblems.push_back(std::move(d));
        }

    m_Problems = gameProblems;
    m_Problems.insert(m_Problems.end(), dataProblems.begin(), dataProblems.end());
    m_Problems.insert(m_Problems.end(), scene.diagnostics.begin(), scene.diagnostics.end());
    std::stable_sort(m_Problems.begin(), m_Problems.end(),
                     [](const Diagnostic& a, const Diagnostic& b) { return a.error && !b.error; });

    m_OldPicture = broken;
    for (const auto& d : scene.diagnostics)   // the layer it couldn't read
        if (!scene.readable && m_OldPicture.empty() && d.error) m_OldPicture = FileName(d.file);
    if (!m_OldPicture.empty() && m_Picture.w > 0) {
        statusLine = "showing the last good picture (see Problems)";
        return;
    }
    m_NamedBy = MapChecks::NamesOfCells(m_Map, scene.props, warps, maps);
    if (!sameData) {
        m_Warps = std::move(loadedWarps);
        m_Catalog = std::move(loaded);
        m_Grade = loadedGrade;
        m_MapSet = std::move(fresh);
        m_MapSet->Rebind(m_Catalog);
        m_HaveData = true;
        m_DataBytes = std::move(dataBytes);
        m_DataBroken = broken;
        m_DataProblems = std::move(dataProblems);
    }
    // Only what changed is drawn again, if the images and the grade are as they were.
    bool sameImages = sameGrade && m_Picture.w > 0 && m_PictureOptions == options;
    for (const auto& [file, time] : drawnFrom) {
        if (!sameImages) break;
        const std::string ending = fs::u8path(file).extension().u8string();
        if (ending == ".csv" || ending == ".json" || ending == ".txt") continue;   // they change what is drawn, not how
        const auto now = m_Times.find(file);
        sameImages = now == m_Times.end() || now->second == time;
    }
    const std::optional<MapPreview::PixelRect> part = sameImages ? MapPreview::ChangedPart(m_Scene, scene, options) : std::nullopt;
    m_Scene = std::move(scene);
    if (part) RedrawPart(*part);
    else Redraw();
    for (const bool ground : {false, true}) SyncLayer(m_Edits[m_Map], ground);
    SyncJournal();
    std::vector<std::string> added;   // images used for the first time
    for (const auto& file : Dependencies())
        if (!m_Times.count(file)) added.push_back(file);
    for (const auto& [file, time] : ReadTimes(added)) m_Times.emplace(file, time);
}

void MapViewerModel::Redraw() {
    m_Picture = MapPreview::Render(m_Scene, m_Catalog, m_Images, m_Grade, options);
    m_PictureOptions = options;
    m_RedrawnAll = true;
}

void MapViewerModel::RedrawPart(const MapPreview::PixelRect& part) {
    if (part.w <= 0 || part.h <= 0) return;
    MapPreview::RenderPart(m_Picture, part, m_Scene, m_Images, m_Grade, options);
    if (m_Redrawn.w <= 0) {
        m_Redrawn = part;
        return;
    }
    const int x0 = std::min(m_Redrawn.x, part.x), y0 = std::min(m_Redrawn.y, part.y);
    const int x1 = std::max(m_Redrawn.x + m_Redrawn.w, part.x + part.w), y1 = std::max(m_Redrawn.y + m_Redrawn.h, part.y + part.h);
    m_Redrawn = {x0, y0, x1 - x0, y1 - y0};
}

std::optional<MapPreview::PixelRect> MapViewerModel::TakeRedrawn() {
    const bool all = m_RedrawnAll;
    const MapPreview::PixelRect part = m_Redrawn;
    m_RedrawnAll = false;
    m_Redrawn = {};
    if (all) return std::nullopt;
    return part;
}

bool MapViewerModel::Poll() {
    std::vector<std::string> files;
    for (const auto& [file, time] : m_Times) files.push_back(file);
    std::string changed;
    fs::file_time_type when{};
    for (const auto& [file, time] : ReadTimes(files)) {
        if (time == m_Times[file]) continue;
        changed = FileName(file);
        when = time;
    }
    if (changed.empty()) return false;

    statusLine.clear();
    m_StepsLost = false;
    Rebuild();
    if (statusLine.empty()) {
        const float seconds = std::chrono::duration<float>(fs::file_time_type::clock::now() - when).count();
        char text[32] = "";
        if (seconds >= 0 && seconds < 60) std::snprintf(text, sizeof(text), " %.2f s", seconds);
        statusLine = "redrawn" + std::string(text) + " after " + changed + " changed";
        if (m_StepsLost) statusLine += "; the undo steps from before that are gone";
    }
    return true;
}

glm::vec2 MapViewerModel::PointAtPixel(float px, float py) const {
    const glm::ivec2 origin = MapPreview::CellToPixel(m_Scene, options, 0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * options.scale;
    return {(px - static_cast<float>(origin.x)) / pitch, (py - static_cast<float>(origin.y)) / pitch};
}

glm::ivec2 MapViewerModel::CellAtPixel(float px, float py) const {
    const glm::ivec2 origin = MapPreview::CellToPixel(m_Scene, options, 0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * options.scale;
    return {static_cast<int>(std::floor((px - origin.x) / pitch)), static_cast<int>(std::floor((py - origin.y) / pitch))};
}

Footprint MapViewerModel::FootprintAt(int x, int y) const {
    const Sprite* best = nullptr;
    for (size_t i : MapPreview::ArtAt(m_Scene, x, y)) {
        const Sprite& s = m_Scene.sprites[i];
        if (s.kind == EntryKind::PROP && (!best || (s.x == x && s.y == y))) best = &s;
    }
    return best ? MapPreview::FootprintOf(m_Scene, best - m_Scene.sprites.data()) : Footprint{};
}

// The ground and the id in a cell.
std::string MapViewerModel::CellText(int x, int y) const {
    std::ostringstream out;
    const int ground = MapGrid::CellAt(m_Scene.ground, x, y, -1), id = MapGrid::CellAt(m_Scene.props, x, y, -1);
    if (simple) return SimpleCellText(ground, id, x, y);
    if (const CatalogEntry* e = m_Catalog.Find(ground, true)) {
        out << " | ground " << ground << ' ' << e->label << (e->walkable ? "" : ", not walkable");
    } else if (ground == -1) {
        out << " | no ground tile, not walkable";
    } else {
        out << " | ground " << ground << " unknown id";
    }
    if (id <= 0) return out.str();
    const CatalogEntry* e = m_Catalog.Find(id, false);
    if (!e) {
        out << " | " << id << " unknown id";
    } else if (e->kind == EntryKind::NPC) {
        out << " | NPC " << id << ' ' << e->label;
        if (!e->npcVisible) out << ", never drawn (\"visible\": false)";
        if (e->moves) out << ", walks around";
        if (e->sightRange > 0) out << ", walks up to a player it sees";
        out << ", blocks the player" << (e->visibleIf.is_null() ? "" : " only when its visibleIf holds");
    } else if (e->kind == EntryKind::ITEM) {
        out << " | item " << id << ' ' << e->label;
    } else {
        out << " | prop " << id << ' ' << e->label;
        if (e->images.empty()) out << ", invisible";
        for (const auto& s : m_Scene.sprites) {
            if (s.kind != EntryKind::PROP || s.x != x || s.y != y) continue;
            auto cells = [](float size) { return std::max(1L, std::lround(std::ceil(size / GameConfig::EFFECTIVE_TILE_SIZE - 0.1f))); };
            out << ", " << cells(s.rect.w) << 'x' << cells(s.rect.h) << " cells";
            break;
        }
        out << (e->walkable ? ", walkable" : ", solid");
    }
    return out.str();
}

std::string MapViewerModel::SimpleCellText(int ground, int id, int x, int y) const {
    std::ostringstream out;
    if (const CatalogEntry* e = m_Catalog.Find(ground, true))
        out << " | " << MapEditor::DisplayName(*e) << (e->walkable ? "" : ", can't be walked on");
    else
        out << " | no ground: can't be walked on";
    if (id <= 0) return out.str();
    const CatalogEntry* e = m_Catalog.Find(id, false);
    if (!e) return out.str() + " | something the game doesn't know (see Problems)";
    if (e->kind == EntryKind::NPC) {
        out << " | " << MapEditor::DisplayName(*e) << ", a person";
        if (!e->npcVisible) out << " who is never seen";
        if (e->moves) out << " who walks around";
        if (e->sightRange > 0) out << " who comes up to the player on seeing them";
        if (!e->visibleIf.is_null()) out << " (there only at times)";
    } else if (e->kind == EntryKind::ITEM) {
        out << " | " << MapEditor::DisplayName(*e) << ", to pick up";
    } else if (id == GameConfig::PROP_INVISIBLE_WALL) {
        out << " | a wall: the player can't walk here";
    } else if (id == GameConfig::PROP_INVISIBLE_DOOR) {
        out << " | a door";
    } else {
        out << " | " << MapEditor::DisplayName(*e);
        const bool walkable = !m_Scene.blocked[static_cast<size_t>(y) * m_Scene.w + x];
        out << (walkable ? ", can be walked on" : ", can't be walked through");
    }
    return out.str();
}

std::string MapViewerModel::HoverText(int x, int y) const {
    if (x < 0 || y < 0 || x >= m_Scene.w || y >= m_Scene.h) return "";
    std::ostringstream out;
    out << "x " << x << ", y " << y << CellText(x, y);

    const bool door = MapGrid::CellAt(m_Scene.props, x, y, -1) == GameConfig::PROP_INVISIBLE_DOOR;
    for (const auto& m : m_Scene.markers) {
        const bool here = m.x == x && m.y == y;
        const char* broken = m.bad ? " (broken: see Problems)" : "";
        if (m.kind == Marker::WARP_FROM && here) out << "\na warp to " << m.text << " starts here" << broken;
        if (m.kind == Marker::WARP_TO && here) out << "\nthe warp from " << m.text << " lands here" << broken;
        if (m.kind == Marker::WARP_FROM && door && std::abs(m.x - x) + std::abs(m.y - y) == 1)
            out << "\nthe door of the warp at " << m.x << ',' << m.y << " to " << m.text;
    }

    for (const auto& zone : m_Scene.zones)
        if (zone.Contains(x, y)) out << "\nin the zone " << zone.id;
    if (StartHere() == glm::ivec2(x, y)) out << "\na new game starts here";

    if (simple) {   // the warps and zones above, then the problems in words
        for (const auto& d : m_Problems)
            if (d.x == x && d.y == y) out << '\n' << (d.error ? "problem: " : "warning: ") << Plain(d);
        return out.str();
    }
    const bool walkable = !m_Scene.blocked[static_cast<size_t>(y) * m_Scene.w + x];
    for (size_t i : MapPreview::ArtAt(m_Scene, x, y)) {
        const Sprite& s = m_Scene.sprites[i];
        if (s.x == x && s.y == y) continue;   // named in the first line
        out << "\npart of " << s.id << ' ' << m_Catalog.Find(s.id, false)->label << " placed at " << s.x << ',' << s.y;
        if (s.kind == EntryKind::PROP && walkable) out << "; this cell is walkable";
    }
    const Footprint art = FootprintAt(x, y);
    if (art.cells.size() > 1) {
        out << '\n' << art.id << " covers " << art.cells.size() << " cells, ";
        if (art.walkable.empty()) out << "none of them walkable";
        else out << art.walkable.size() << " of them walkable: " << CellRanges(art.walkable);
    }
    if (showCamera) out << "\nwith the player here, the screen shows " << MapPreview::CameraCells(m_Scene, x, y);
    for (const auto& d : m_Problems)   // marked on the map
        if (d.x == x && d.y == y) out << '\n' << (d.error ? "error: " : "warning: ") << d.text;
    return out.str();
}

// ---- Editing ----

std::string MapViewerModel::WhyNotEditable() const {
    if (m_BuildCopy && !editCopy && simple) return "this is a copy that is made again and again: change the game's own folder instead";
    if (m_BuildCopy && !editCopy)
        return "this is the build folder's copy of Resources, which the next build overwrites: point "
               "RPGENGINE_RESOURCE_DIR at the game's own Resources folder to edit it (or pass --edit-copy)";
    if (m_OldPicture.empty()) return "";
    if (simple) return "nothing can be changed while one of the game's files can't be read (see Problems)";
    return "editing is off until " + m_OldPicture + " can be read (see Problems)";
}

bool MapViewerModel::CanUndo() const {
    const auto it = m_Edits.find(m_Map);
    return it != m_Edits.end() && it->second.done > 0;
}

bool MapViewerModel::CanRedo() const {
    const auto it = m_Edits.find(m_Map);
    return it != m_Edits.end() && it->second.done < it->second.order.size();
}

// Reads the layer again if it changed outside; that ends its undo steps, not the other layer's.
void MapViewerModel::SyncLayer(Edits& edits, bool ground) {
    MapDocument& layer = edits.Layer(ground);
    if (layer.Path().empty()) {
        layer.Load(LayerCsv(ground));
    } else if (layer.ReloadIfChanged()) {
        const auto applied = edits.order.begin() + static_cast<std::ptrdiff_t>(edits.done);
        const size_t before = edits.order.size();
        const bool both = std::any_of(edits.order.begin(), edits.order.end(), [](const Turn& t) { return t.both; });
        // The other layer can't go back to another size alone, so with a step of both its steps end too.
        if (both) edits.Layer(!ground).ForgetSteps();
        auto inIt = [&](const Turn& t) { return (t.journal == 0 || t.cell) && (both || t.ground == ground); };
        for (const Turn& t : edits.order)
            if (t.cell && inIt(t)) m_Journal.Forget(t.journal);   // half of it can't come back
        edits.done -= static_cast<size_t>(std::count_if(edits.order.begin(), applied, inIt));
        edits.order.erase(std::remove_if(edits.order.begin(), edits.order.end(), inIt), edits.order.end());
        m_StepsLost |= edits.order.size() != before;
    }
    // Saved again since the picture was made: the next Poll draws it.
    if (m_OldPicture.empty() && layer.Cells() != (ground ? m_Scene.ground : m_Scene.props)) m_OldPicture = FileName(LayerCsv(ground));
}

// Copies a file before its first change, as undo ends with the window and
// git only has what was committed.
bool MapViewerModel::KeepCopy(const std::string& name, const std::string& ending, const std::string& text,
                              std::string& where) const {
    return EditJournal::KeepCopy(m_Dir + "/backup", name, ending, text, where);
}

bool MapViewerModel::AfterWrite(SafeFile::Result result, bool ground, const std::string& done, const std::string& error) {
    if (result == SafeFile::Result::FAILED) {
        statusLine = "nothing was changed: " + error;
        return false;
    }
    if (result == SafeFile::Result::CHANGED) {
        Rebuild();
        statusLine = FileName(LayerCsv(ground)) + " was changed outside; your last action was not applied";
        return false;
    }
    Rebuild();
    statusLine = done;
    return true;
}

bool MapViewerModel::CopyFirst(Edits& edits, bool ground, std::string& done) {
    MapDocument& layer = edits.Layer(ground);
    if (layer.backedUp) return true;
    std::string copy;
    if (!KeepCopy(m_Map + (ground ? "_ground" : "_props"), ".csv", layer.Text(), copy)) {
        statusLine = "nothing was changed: can't keep a copy of the map in " + copy;
        return false;
    }
    layer.backedUp = true;
    done += " (the file as it was: " + copy + ")";
    return true;
}

namespace {
// DONE if both files still hold what the documents do. Asked before a change to
// both, so that one isn't written when the other can't be.
SafeFile::Result BothAsRead(const MapDocument& ground, const MapDocument& props, std::string& error) {
    for (const MapDocument* layer : {&ground, &props}) {
        std::string now;
        if (!SafeFile::Read(layer->Path(), now)) {
            error = "can't read " + FileName(layer->Path());
            return SafeFile::Result::FAILED;
        }
        if (now != layer->Text()) return SafeFile::Result::CHANGED;
    }
    return SafeFile::Result::DONE;
}
}  // namespace

bool MapViewerModel::DoBigger(Edits& edits, const MapEdit& edit, const std::string& done) {
    std::string error, what, ignored;
    auto result = BothAsRead(edits.ground, edits.props, error);
    if (result != SafeFile::Result::DONE) return AfterWrite(result, true, "", error);
    MapDocument &first = edits.Layer(edit.ground), &second = edits.Layer(!edit.ground);
    result = first.Apply(edit.cells, edit.message, error, edit.grow);
    if (result != SafeFile::Result::DONE) return AfterWrite(result, edit.ground, "", error);
    result = second.Apply({}, edit.message, error, edit.grow);
    if (result != SafeFile::Result::DONE) first.Undo(what, ignored);
    first.ForgetRedo();
    second.ForgetRedo();
    ForgetRedo(edits);
    if (result == SafeFile::Result::DONE) {
        const glm::ivec2 shift(edit.grow.left, edit.grow.top);
        edits.order.push_back({edit.ground, true, shift});
        ++edits.done;
        m_Shift += shift;
    }
    return AfterWrite(result, !edit.ground, done, error);
}

SafeFile::Result MapViewerModel::StepBoth(Edits& edits, bool undo, std::string& what, std::string& error) {
    auto result = BothAsRead(edits.ground, edits.props, error);
    if (result != SafeFile::Result::DONE) return result;
    auto step = undo ? &MapDocument::Undo : &MapDocument::Redo, back = undo ? &MapDocument::Redo : &MapDocument::Undo;
    result = (edits.ground.*step)(what, error);
    if (result != SafeFile::Result::DONE) return result;
    result = (edits.props.*step)(what, error);
    std::string ignored;
    if (result != SafeFile::Result::DONE) (edits.ground.*back)(what, ignored);
    return result;
}

bool MapViewerModel::Do(const MapEdit& edit) {
    std::string error = WhyNotEditable();
    if (!error.empty() || (edit.cells.empty() && !edit.grow.Any())) {
        statusLine = error.empty() ? edit.message : error;
        return false;
    }
    Edits& edits = m_Edits[m_Map];
    MapDocument& layer = edits.Layer(edit.ground);
    std::string done = edit.message;
    if (m_MapSet) done += MapEditor::TriggerNote(m_MapSet->Data("triggers.json"), m_Scene, edit);   // (the status, not the step's name)
    if (!CopyFirst(edits, edit.ground, done)) return false;
    if (edit.grow.Any()) return CopyFirst(edits, !edit.ground, done) && DoBigger(edits, edit, done);
    const size_t steps = layer.Done();
    const auto result = layer.Apply(edit.cells, edit.message, error);
    if (layer.Done() > steps) {   // a step, so nothing can be redone any more
        edits.Layer(!edit.ground).ForgetRedo();
        ForgetRedo(edits);
        ++edits.done;
        edits.order.push_back({edit.ground, false, {0, 0}});
    }
    return AfterWrite(result, edit.ground, done, error);
}

bool MapViewerModel::Save(AssetForm& form) {
    statusLine = WhyNotEditable();
    if (statusLine.empty()) statusLine = Problem(form);
    if (!statusLine.empty()) return false;
    SyncJournal();
    AssetForm saved = form;
    if (form.id == 0) saved.id = AssetRegistry::FreeId(m_Catalog, form.ground);
    const std::string name = form.ground ? "tiles" : "props", file = name + ".json", path = m_Root + "/data/" + file;
    std::string out, error, ignored;
    if (!SafeFile::Read(path, ignored)) {
        statusLine = "nothing was changed: can't read " + file;
        return false;
    }
    const std::string text = m_Journal.Text(path);
    // Compared with the entry the form was opened on: the file may have changed since it was drawn.
    const auto list = nlohmann::json::parse(text, nullptr, false);
    bool there = false;
    if (list.is_object() && list.contains(name) && list[name].is_array())
        for (const auto& e : list[name]) there |= e.is_object() && e.contains("id") && e["id"] == saved.id;
    if (there != (form.id != 0)) {
        statusLine = file + " was changed outside; nothing was saved. Try again.";
        return false;
    }
    if (!AssetRegistry::Write(text, saved, out, error)) {
        statusLine = "nothing was changed: " + error;
        return false;
    }
    const bool added = form.id == 0;
    const std::string done = std::string(added ? "added " : "changed ") + (form.ground ? "tile " : "prop ") + std::to_string(saved.id) +
                             " " + (form.ground ? saved.image : saved.name) + " in " + file;
    if (!WriteFiles({{path, out}}, done)) return false;
    form = saved;
    return true;
}

bool MapViewerModel::Create(const NewMap& map) {
    std::string error;
    if (!NewMaps::Create(map, m_Catalog, error)) {
        statusLine = "no map was made: " + error;
        return false;
    }
    statusLine = "made " + map.name + "; to get there in the game, add warps in connections.txt";
    return true;
}

bool MapViewerModel::MayShift(size_t first, size_t last) {
    const Edits& edits = m_Edits[m_Map];
    bool shifts = false;
    for (size_t i = first; i < last; ++i) shifts |= edits.order[i].shift != glm::ivec2(0, 0);
    if (!shifts || m_NamedBy.empty()) return true;
    statusLine = "not done: it would give every cell of the map a new number, and these use them now: " + NamedBy();
    return false;
}

bool MapViewerModel::Undo() {
    if (!CanUndo() || !WhyNotEditable().empty()) return false;
    std::string what, error;
    Edits& edits = m_Edits[m_Map];
    if (!MayShift(edits.done - 1, edits.done)) return false;
    const Turn turn = edits.order[edits.done - 1];
    if (turn.journal) return StepJournal(turn, true);
    const auto result = turn.both ? StepBoth(edits, true, what, error) : edits.Layer(turn.ground).Undo(what, error);
    if (result == SafeFile::Result::DONE) {
        --edits.done;
        m_Shift -= turn.shift;
    }
    return AfterWrite(result, turn.ground, "undone: " + what, error);
}

std::vector<MapViewerModel::Step> MapViewerModel::History() const {
    std::vector<Step> out;
    const auto it = m_Edits.find(m_Map);
    if (it == m_Edits.end()) return out;
    const Edits& edits = it->second;
    size_t props = 0, ground = 0;   // the layers' steps taken by the turns before
    for (size_t i = 0; i < edits.order.size(); ++i) {
        const Turn& turn = edits.order[i];
        std::string what;
        if (turn.journal) {
            what = m_Journal.What(turn.journal);
            props += turn.cell ? 1 : 0;
        } else if (turn.both) {
            what = edits.Layer(turn.ground).What(turn.ground ? ground : props);
            ++ground;
            ++props;
        } else {
            what = turn.ground ? edits.ground.What(ground++) : edits.props.What(props++);
        }
        out.push_back({what.empty() ? "a change" : what, i < edits.done});
    }
    return out;
}

bool MapViewerModel::StepTo(size_t done) {
    const auto it = m_Edits.find(m_Map);
    if (it == m_Edits.end()) return done == 0;
    while (it->second.done > done)
        if (!Undo()) return false;
    while (it->second.done < done)
        if (!Redo()) return false;
    return true;
}

bool MapViewerModel::Redo() {
    if (!CanRedo() || !WhyNotEditable().empty()) return false;
    std::string what, error;
    Edits& edits = m_Edits[m_Map];
    if (!MayShift(edits.done, edits.done + 1)) return false;
    const Turn turn = edits.order[edits.done];
    if (turn.journal) return StepJournal(turn, false);
    const auto result = turn.both ? StepBoth(edits, false, what, error) : edits.Layer(turn.ground).Redo(what, error);
    if (result == SafeFile::Result::DONE) {
        ++edits.done;
        m_Shift += turn.shift;
    }
    return AfterWrite(result, turn.ground, "done again: " + what, error);
}

bool MapViewerModel::UndoAll() {
    if (!CanUndo() || !WhyNotEditable().empty()) return false;
    Edits& edits = m_Edits[m_Map];
    if (!MayShift(0, edits.done)) return false;
    const std::string all = "undone: every change since the map was read; Redo brings them back";
    const auto end = edits.order.begin() + static_cast<std::ptrdiff_t>(edits.done);
    if (std::any_of(edits.order.begin(), end, [](const Turn& t) { return t.journal != 0; })) {
        // Steps of whole files go back one by one, in the journal's order.
        while (CanUndo())
            if (!Undo()) return false;
        statusLine = all;
        return true;
    }
    if (std::any_of(edits.order.begin(), end, [](const Turn& t) { return t.both; })) {
        // Both layers or neither: they must keep the same size.
        std::string error, what, ignored;
        auto result = BothAsRead(edits.ground, edits.props, error);
        if (result != SafeFile::Result::DONE) return AfterWrite(result, true, "", error);
        const size_t steps = edits.ground.Done();
        result = edits.ground.UndoAll(error);
        if (result != SafeFile::Result::DONE) return AfterWrite(result, true, "", error);
        result = edits.props.UndoAll(error);
        if (result != SafeFile::Result::DONE) {
            while (edits.ground.Done() < steps && edits.ground.Redo(what, ignored) == SafeFile::Result::DONE) {}
            return AfterWrite(result, false, "", error);
        }
        for (; edits.done > 0; --edits.done) m_Shift -= edits.order[edits.done - 1].shift;
        return AfterWrite(result, false, all, "");
    }
    for (const bool ground : {false, true}) {
        if (!edits.Layer(ground).CanUndo()) continue;
        std::string error;
        const auto result = edits.Layer(ground).UndoAll(error);
        if (result != SafeFile::Result::DONE) return AfterWrite(result, ground, "", error);
        // This layer's steps now come after the ones still applied.
        const auto applied = edits.order.begin() + static_cast<std::ptrdiff_t>(edits.done);
        const auto undone = std::stable_partition(edits.order.begin(), applied, [&](const Turn& t) { return t.ground != ground; });
        edits.done = static_cast<size_t>(undone - edits.order.begin());
    }
    return AfterWrite(SafeFile::Result::DONE, false, all, "");
}

// ---- Warps ----

WarpEnd MapViewerModel::WarpEndAt(glm::ivec2 cell, bool landing) const {
    MapPreview::MapLayers layers;   // as drawn, which is as the files are
    layers.ground.cells = m_Scene.ground;
    layers.props.cells = m_Scene.props;
    return landing ? WarpEditor::LandingAt(m_Map, layers, m_Catalog, cell) : WarpEditor::EndAt(m_Map, layers, m_Catalog, m_Warps, cell);
}

bool MapViewerModel::StartWarp(glm::ivec2 cell) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    const WarpEnd end = WarpEndAt(cell, false);
    if (!end.problem.empty()) {
        statusLine = end.problem;
        return false;
    }
    if (end.newDoor && !Do({{{end.door.x, end.door.y, GameConfig::PROP_INVISIBLE_DOOR}}, "a door", false, {}})) return false;
    m_WarpFrom = end;
    m_WarpFrom.newDoor = false;
    statusLine = "from " + end.map + " " + std::to_string(end.stand.x) + "," + std::to_string(end.stand.y) + "; now open the other map and click where it leads";
    return true;
}

bool MapViewerModel::FinishWarp(glm::ivec2 cell, bool back) {
    statusLine = m_WarpFrom.map.empty() ? "click where the warp starts first" : WhyNotEditable();
    if (!statusLine.empty()) return false;
    const WarpEnd end = WarpEndAt(cell, !back), from = m_WarpFrom;
    if (!end.problem.empty()) statusLine = end.problem;
    else if (end.map == from.map && end.stand == from.stand) statusLine = "that is where the warp starts";
    const std::string path = m_Root + "/maps/connections.txt";
    std::string ignored;
    if (statusLine.empty() && !SafeFile::Read(path, ignored)) statusLine = "can't read connections.txt";
    if (!statusLine.empty()) return false;
    SyncJournal();
    const std::string text = m_Journal.Text(path);
    if (end.newDoor && !Do({{{end.door.x, end.door.y, GameConfig::PROP_INVISIBLE_DOOR}}, "a door", false, {}})) return false;
    auto name = [](const WarpEnd& e) { return e.map + " " + std::to_string(e.stand.x) + "," + std::to_string(e.stand.y); };
    if (!WriteFiles({{path, WarpEditor::Add(text, from, end, back)}}, "joined " + name(from) + " to " + name(end) + (back ? ", both ways" : ", one way")))
        return false;
    CancelWarp();
    return true;
}

std::vector<ContentTools::Warp> MapViewerModel::WarpsHere() const {
    std::vector<ContentTools::Warp> here;
    for (const auto& w : m_Warps)
        if (w.from == m_Map || w.to == m_Map) here.push_back(w);
    return here;
}

bool MapViewerModel::RemoveWarp(const ContentTools::Warp& warp) {
    SyncJournal();
    const std::string path = m_Root + "/maps/connections.txt";
    std::string ignored, now;
    if (!SafeFile::Read(path, ignored) || !WarpEditor::Remove(m_Journal.Text(path), warp, now)) {
        Rebuild();
        statusLine = "connections.txt was changed outside; nothing was removed";
        return false;
    }
    return WriteFiles({{path, now}}, "removed the warp from " + warp.from + " to " + warp.to + "; its door (990) is still there");
}

// ---- Whole files: the journal ----

std::vector<Zone> MapViewerModel::AllZones() {
    SyncJournal();
    return ZoneEditor::ZonesIn(m_Journal.Text(m_Root + "/data/zones.json"));
}

std::vector<std::string> MapViewerModel::ZoneUsers(const std::string& id) {
    SyncJournal();
    return ZoneEditor::UsedBy(nlohmann::json::parse(m_Journal.Text(m_Root + "/data/triggers.json"), nullptr, false), id);
}

bool MapViewerModel::AddZone(const Zone& zone) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    std::error_code ec;   // a game's first zones.json points at the schema if the game has one
    const bool schema = std::filesystem::exists(std::filesystem::u8path(m_Root + "/schemas/zones.schema.json"), ec);
    return WriteZones(ZoneEditor::Add(m_Journal.Text(m_Root + "/data/zones.json"), zone, m_Scene.w, m_Scene.h,
                                      schema ? "../schemas/zones.schema.json" : ""));
}

bool MapViewerModel::ChangeZone(const std::string& id, const Zone& to) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    return WriteZones(ZoneEditor::Change(m_Journal.Text(m_Root + "/data/zones.json"), id, to, m_Scene.w, m_Scene.h));
}

bool MapViewerModel::RenameZone(const std::string& from, const std::string& to) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    return WriteZones(ZoneEditor::Rename(m_Journal.Text(m_Root + "/data/zones.json"),
                                         m_Journal.Text(m_Root + "/data/triggers.json"), from, to));
}

bool MapViewerModel::RemoveZone(const std::string& id) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    return WriteZones(ZoneEditor::Remove(m_Journal.Text(m_Root + "/data/zones.json"),
                                         m_Journal.Text(m_Root + "/data/triggers.json"), id));
}

bool MapViewerModel::WriteZones(const ZoneEditor::Edit& edit) {
    if (!edit.error.empty()) {
        statusLine = "nothing was changed: " + edit.error;
        return false;
    }
    std::vector<EditJournal::Write> writes;   // ("" is a file to take away: only the files that change)
    if (!edit.zones.empty()) writes.emplace_back(m_Root + "/data/zones.json", edit.zones);
    if (!edit.triggers.empty()) writes.emplace_back(m_Root + "/data/triggers.json", edit.triggers);
    if (writes.empty()) return false;   // as it is
    return WriteFiles(writes, edit.what);
}

bool MapViewerModel::WriteFiles(const std::vector<EditJournal::Write>& writes, const std::string& done) {
    std::string status;
    int id = 0;
    const auto result = m_Journal.Do(writes, done, status, &id);
    if (result == SafeFile::Result::DONE) {
        Edits& edits = m_Edits[m_Map];
        ForgetRedo(edits);
        edits.order.push_back({false, false, {0, 0}, id});
        ++edits.done;
    }
    Rebuild();
    statusLine = status;
    return result == SafeFile::Result::DONE;
}

bool MapViewerModel::StepJournal(const Turn& turn, bool undo) {
    if ((undo ? m_Journal.NextUndo() : m_Journal.NextRedo()) != turn.journal) {
        statusLine = std::string("not ") + (undo ? "undone" : "done again") +
                     ": a change to the same kind of file made in another map comes first; open that map to undo it";
        return false;
    }
    std::string status, what, error;
    Edits& edits = m_Edits[m_Map];
    MapDocument& layer = edits.Layer(false);
    SafeFile::Result result = SafeFile::Result::DONE;
    if (turn.cell && undo) {   // the cell, then the file; both or neither
        result = layer.Undo(what, error);
        if (result == SafeFile::Result::DONE && (result = m_Journal.Undo(status)) != SafeFile::Result::DONE) layer.Redo(what, error);
    } else if (turn.cell) {
        result = m_Journal.Redo(status);
        if (result == SafeFile::Result::DONE && (result = layer.Redo(what, error)) != SafeFile::Result::DONE) {
            std::string ignored;
            m_Journal.Undo(ignored);
            status = error;
        }
    } else {
        result = undo ? m_Journal.Undo(status) : m_Journal.Redo(status);
    }
    if (result == SafeFile::Result::DONE) undo ? --edits.done : ++edits.done;
    else if (status.empty()) status = "nothing was changed: " + error;
    Rebuild();
    statusLine = status;
    return result == SafeFile::Result::DONE;
}

// ---- People ----

bool MapViewerModel::PlacePerson(const nlohmann::ordered_json& entry, glm::ivec2 cell, int* placed) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    const int id = NpcEditor::FreeId(m_Catalog);
    const std::string path = m_Root + "/data/npcs.json";
    std::string out, error, ignored;
    if (id == 0) statusLine = "every NPC id is used";
    else if (cell.x < 0 || cell.y < 0 || cell.x >= m_Scene.w || cell.y >= m_Scene.h) statusLine = "that cell is outside the map";
    else if (!SafeFile::Read(path, ignored)) statusLine = "nothing was changed: can't read npcs.json";
    else if (!JsonEdit::Apply(m_Journal.Text(path), {JsonEdit::Change::Insert("npcs", NpcEditor::WithId(entry, id))}, out, error))
        statusLine = "nothing was changed: npcs.json: " + error;
    if (!statusLine.empty()) return false;

    const std::string name = entry.contains("name") && entry["name"].is_string() ? " " + entry["name"].get<std::string>() : "";
    std::string done = "a new person, NPC " + std::to_string(id) + name + ", in " + std::to_string(cell.x) + "," + std::to_string(cell.y);
    Edits& edits = m_Edits[m_Map];
    if (!CopyFirst(edits, false, done)) return false;
    std::string status;
    int step = 0;
    if (m_Journal.Do({{path, out}}, done, status, &step) != SafeFile::Result::DONE) {
        Rebuild();
        statusLine = status;
        return false;
    }
    Rebuild();   // the catalog knows the new id now
    const MapEdit edit = MapEditor::Place(m_Scene, m_Catalog, id, cell.x, cell.y);
    MapDocument& layer = edits.Layer(false);
    const size_t steps = layer.Done();
    const auto result = edit.cells.empty() ? SafeFile::Result::FAILED : layer.Apply(edit.cells, done, error);
    if (result != SafeFile::Result::DONE || layer.Done() == steps) {   // the entry goes again
        m_Journal.Undo(ignored);
        m_Journal.ForgetRedo();
        Rebuild();
        statusLine = "nothing was changed: " + (edit.cells.empty() ? edit.message : error);
        return false;
    }
    edits.Layer(true).ForgetRedo();
    ForgetRedo(edits);
    edits.order.push_back({false, false, {0, 0}, step, true});
    ++edits.done;
    if (placed) *placed = id;
    return AfterWrite(result, false, status, error);
}

bool MapViewerModel::SetNpcField(int id, const std::string& field, const nlohmann::ordered_json& value) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    const std::string path = m_Root + "/data/npcs.json";
    std::string ignored, out, error;
    if (!SafeFile::Read(path, ignored)) {
        statusLine = "nothing was changed: can't read npcs.json";
        return false;
    }
    const nlohmann::ordered_json before = NpcEntry(id);
    if (!before.is_object()) {
        statusLine = "nothing was changed: NPC " + std::to_string(id) + " is no longer in npcs.json";
        return false;
    }
    const bool remove = value.is_null();
    if (remove ? !before.contains(field) : before.contains(field) && before[field] == value) return false;   // as it is
    const auto change = remove ? JsonEdit::Change::Remove("npcs", id, field) : JsonEdit::Change::Set("npcs", id, field, value);
    if (!JsonEdit::Apply(m_Journal.Text(path), {change}, out, error)) {
        statusLine = "nothing was changed: npcs.json: " + error;
        return false;
    }
    const std::string name = before.contains("name") && before["name"].is_string() ? " " + before["name"].get<std::string>() : "";
    return WriteFiles({{path, out}}, std::string(remove ? "took out " : "changed ") + "\"" + field + "\" of NPC " + std::to_string(id) + name);
}

bool MapViewerModel::LetThemChoose(int id, std::string* conversation) {
    statusLine = WhyNotEditable();
    if (!statusLine.empty()) return false;
    SyncJournal();
    const std::string npcs = m_Root + "/data/npcs.json", dialogues = m_Root + "/data/dialogues.json";
    const auto refused = [this](const std::string& why) {
        statusLine = "nothing was changed: " + why;
        return false;
    };
    const nlohmann::ordered_json entry = NpcEntry(id);
    if (!entry.is_object()) return refused("NPC " + std::to_string(id) + " is no longer in npcs.json");
    const nlohmann::ordered_json said = entry.contains("dialogue") ? entry["dialogue"] : nlohmann::ordered_json();
    if (said.is_string()) return refused("they have a conversation already");
    if (const std::string why = NpcEditor::ChoiceBlocked(said); !why.empty()) return refused(why);
    std::string before, people, error, made;
    if (!StoryEditor::Detail::Read(dialogues, before)) return refused("can't read dialogues.json");
    const std::string name = entry.contains("name") && entry["name"].is_string() ? entry["name"].get<std::string>() : "";
    const auto talk = DialogueEditor::NewChoice(
        before.empty() ? StoryEditor::Detail::NewFile(m_Root, "dialogues.schema.json", {"dialogues"}) : before, name,
        ArgValue::List(said[0]["lines"]), &made);
    if (!talk.Ok()) return refused(talk.error);
    if (!JsonEdit::Apply(m_Journal.Text(npcs), {JsonEdit::Change::Set("npcs", id, "dialogue", made)}, people, error))
        return refused("npcs.json: " + error);
    if (!WriteFiles({{npcs, people}, {dialogues, talk.text, before}},
                    "the player can answer " + (name.empty() ? "NPC " + std::to_string(id) : name) + " now (the conversation " + made + ")"))
        return false;
    if (conversation) *conversation = made;
    return true;
}

// ---- The game itself: game.json ----

std::string MapViewerModel::WhyNotGame() const {
    if (!m_HasGame) return "this game has no game.json: its title and its start are in its code";
    const std::string why = WhyNotEditable();
    if (!why.empty() || m_GameBroken.empty()) return why;
    return simple ? "the game's title and start can't be read now (see Problems)" : m_GameBroken;
}

glm::ivec2 MapViewerModel::StartHere() const {
    const bool here = m_HasGame && !m_Map.empty() && m_GameFile.start.map == m_Map;
    return here ? glm::ivec2(m_GameFile.start.x, m_GameFile.start.y) : glm::ivec2(-1, -1);
}

std::string MapViewerModel::WhyNotStart(int x, int y) const {
    if (const std::string why = WhyNotGame(); !why.empty()) return why;
    PlayStart start;
    start.map = m_Map;
    start.x = x;
    start.y = y;
    return PlayFromHere::Problem(start, m_Scene);
}

std::string MapViewerModel::StartHint(int x, int y) const {
    if (const std::string why = WhyNotStart(x, y); !why.empty()) return why;
    return StartHere() == glm::ivec2(x, y) ? "A new game starts on this cell" : "Every new game will start on this cell (Ctrl+Z takes it back)";
}

bool MapViewerModel::WriteGame(const std::string& text, const std::string& done) {
    const std::string path = GameFile::PathIn(m_Root);
    if (text != m_Journal.Text(path)) return WriteFiles({{path, text}}, done);
    statusLine = done + " already";
    return true;
}

bool MapViewerModel::SetStart(int x, int y) {
    statusLine = WhyNotStart(x, y);
    if (!statusLine.empty()) return false;
    SyncJournal();
    const GameEditor::Result now = GameEditor::WithStart(m_Journal.Text(GameFile::PathIn(m_Root)), {m_Map, x, y});
    if (!now.error.empty()) {
        statusLine = "nothing was changed: " + now.error;
        return false;
    }
    return WriteGame(now.text, "a new game starts at " + m_Map + " " + std::to_string(x) + "," + std::to_string(y));
}

bool MapViewerModel::SetGame(const GameEditor::Change& change) {
    statusLine = WhyNotGame();
    if (!statusLine.empty()) return false;
    SyncJournal();
    const GameEditor::Result now = GameEditor::WithChange(m_Journal.Text(GameFile::PathIn(m_Root)), change);
    if (!now.error.empty()) {
        statusLine = "nothing was changed: " + now.error;
        return false;
    }
    const std::string done = GameEditor::InWords(change);
    return WriteGame(now.text, done.empty() ? "the title and the start menu are as they should be" : done);
}

std::string MapViewerModel::WindowTitle() const {
    const bool titled = m_HasGame && GameEditor::TitleProblem(m_GameFile.title).empty();
    return "Studio: " + (titled ? m_GameFile.title + " - " : std::string()) + m_Map;
}

void MapViewerModel::SetStory(MapPreview::StoryHolds holds) {
    m_Holds = std::move(holds);
    Rebuild();
}

nlohmann::ordered_json MapViewerModel::NpcEntry(int id) {
    const auto file = nlohmann::ordered_json::parse(m_Journal.Text(m_Root + "/data/npcs.json"), nullptr, false);
    if (file.is_object() && file.contains("npcs") && file["npcs"].is_array())
        for (const auto& e : file["npcs"])
            if (Fields(e).Id() == id) return e;
    return nullptr;
}

std::vector<std::string> MapViewerModel::NpcWarnings(int id) {
    const nlohmann::json entry = nlohmann::json::parse(NpcEntry(id).dump());
    return NpcEditor::Warnings(entry, [this](const std::string& file) {
        std::error_code ec;
        if (fs::exists(fs::u8path(m_Root + "/" + file), ec)) return true;
        for (const auto& from : m_Images.Chain())
            if (fs::exists(fs::u8path(from + "/" + file), ec)) return true;
        return false;
    });
}

std::vector<std::string> MapViewerModel::Sprites() const {
    std::vector<std::string> roots = {m_Root};
    roots.insert(roots.end(), m_Images.Chain().begin(), m_Images.Chain().end());
    return NpcEditor::Sprites(roots);
}

std::vector<std::string> MapViewerModel::SpriteFiles() const {
    std::vector<std::string> roots = {m_Root};
    roots.insert(roots.end(), m_Images.Chain().begin(), m_Images.Chain().end());
    std::vector<std::string> names;
    for (const auto& root : roots) {
        std::error_code ec;
        for (const auto& file : fs::directory_iterator(fs::u8path(root) / "npcs", ec))
            names.push_back(file.path().filename().u8string());
    }
    return names;
}

bool MapViewerModel::ImportSprites(const SpriteImport::Plan& plan, const std::string& name) {
    const std::string refused = "no pictures were imported: ";
    if (const std::string why = WhyNotEditable(); !why.empty()) {
        statusLine = refused + why;
        return false;
    }
    if (!plan.Ready()) {
        statusLine = refused + (plan.problems.empty() ? std::string("there are none to import") : plan.problems[0]);
        return false;
    }
    std::vector<EditJournal::Write> writes;
    for (const auto& [from, to] : plan.copies) {
        std::string bytes;
        if (!SafeFile::Read(from, bytes)) {
            statusLine = refused + "can't read " + from;
            return false;
        }
        writes.emplace_back(m_Root + "/" + to, bytes, std::string());   // only where there is no file yet
    }
    std::error_code ec;
    fs::create_directories(fs::u8path(m_Root) / "npcs", ec);
    const size_t n = plan.copies.size();
    return WriteFiles(writes, "imported " + std::to_string(n) + (n == 1 ? " picture" : " pictures") +
                                  ": people can look like " + name + " now (npcs/" + name + "_Down.png" +
                                  (n > 1 ? "..." : "") + ")");
}

SpriteImport::Picture MapViewerModel::PictureOf(const std::string& file) {
    const LoadedImage& img = m_Images.Load(file);
    if (!img.ok) return {{0, 0}, img.missing ? "there is no such file" : img.problem.empty() ? "it isn't a picture" : img.problem};
    return {{img.rgba.w, img.rgba.h}, img.problem};
}

Rgba MapViewerModel::PictureArt(const std::string& file) {
    const LoadedImage& img = m_Images.Load(file);
    if (!img.ok) return {};
    Rgba art = img.rgba;
    if (options.grade) Raster::ApplyGrade(art, m_Grade);
    return art;
}

FriendlyErrors::Words MapViewerModel::PlainWords() const { return FriendlyErrors::WordsOf(m_Catalog); }

std::string MapViewerModel::Plain(const std::string& message) const { return FriendlyErrors::Plain(message, PlainWords()); }

std::string MapViewerModel::Plain(const Diagnostic& problem) const {
    // game.json's own problems name only the field, which says nothing without the file.
    return Plain((FileName(problem.file) == "game.json" ? "game.json: " : "") + problem.text);
}

void MapViewerModel::ForgetRedo(Edits& edits) {
    for (size_t i = edits.done; i < edits.order.size(); ++i)
        if (edits.order[i].journal != 0 && edits.order[i].journal == m_Journal.NextRedo()) m_Journal.ForgetRedo();
    edits.order.resize(edits.done);
}

void MapViewerModel::SyncJournal() {
    if (!m_Journal.Sync().empty()) m_StepsLost = true;
    // Turns whose step is gone: a file it changed was changed outside, or another map's step replaced its redo.
    for (auto& [map, edits] : m_Edits) {
        for (Turn& t : edits.order)   // a new person's cell stays a step of the map
            if (t.cell && !m_Journal.Has(t.journal)) t = Turn{false, false, {0, 0}, 0, false};
        auto gone = [&](const Turn& t) { return t.journal != 0 && !m_Journal.Has(t.journal); };
        const auto applied = edits.order.begin() + static_cast<std::ptrdiff_t>(edits.done);
        edits.done -= static_cast<size_t>(std::count_if(edits.order.begin(), applied, gone));
        edits.order.erase(std::remove_if(edits.order.begin(), edits.order.end(), gone), edits.order.end());
    }
}

std::vector<std::string> MapViewerModel::PlacesOf(int id, glm::ivec2 except) const {
    std::vector<std::string> places;
    for (const auto& name : Maps()) {
        const bool here = name == m_Map;
        const MapLayer layer = here ? m_Scene.props : MapGrid::LoadCsv(m_Root + "/maps/" + name + "_props.csv");
        for (int y = 0; y < static_cast<int>(layer.size()); ++y)
            for (int x = 0; x < static_cast<int>(layer[y].size()); ++x)
                if (layer[y][x] == id && !(here && glm::ivec2(x, y) == except))
                    places.push_back(name + " " + std::to_string(x) + "," + std::to_string(y));
    }
    return places;
}

Footprint MapViewerModel::IfPlaced(int id, int x, int y) {
    const CatalogEntry* e = m_Catalog.Find(id, false);
    if (!e || x < 0 || y < 0 || x >= m_Scene.w || y >= m_Scene.h) return {};
    auto it = m_Covers.find(id);
    if (it == m_Covers.end()) it = m_Covers.emplace(id, MapPreview::CoveredCells(*e, m_Images)).first;
    Footprint f;
    f.id = id;
    f.placed = {x, y};
    for (const auto& c : it->second) {
        const glm::ivec2 cell = f.placed + c;
        if (cell.x < 0 || cell.y < 0 || cell.x >= m_Scene.w || cell.y >= m_Scene.h) continue;
        f.cells.push_back(cell);
        const bool blocked = m_Scene.blocked[static_cast<size_t>(cell.y) * m_Scene.w + cell.x] != 0;
        if (!blocked && (e->walkable || cell != f.placed)) f.walkable.push_back(cell);
    }
    return f;
}

Rgba MapViewerModel::Thumbnail(const CatalogEntry& e, int size) {
    return MapPreview::Thumbnail(e, size, m_Images, m_Grade, options);
}

Rgba MapViewerModel::Art(const CatalogEntry& e) {
    const std::string image = MapPreview::ImageOf(e, m_Images);
    if (image.empty()) return {};
    const LoadedImage& img = m_Images.Load(image);
    Rgba art = img.ok ? img.rgba : Rgba::Blank(16, 16, 0xFFFF00FF);
    if (options.grade) Raster::ApplyGrade(art, m_Grade);
    return art;
}

// ---- One window ----

namespace {

// The program running as `pid`, without its folder and ".exe"; "" if it isn't running,
// "?" if it runs but the system doesn't say as what.
std::string ProcessName(int pid) {
    if (pid <= 0) return "";
    std::string name;
#ifdef _WIN32
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!process) return "";
    DWORD code = 0;
    char path[MAX_PATH * 4] = "";
    DWORD size = sizeof(path);
    const bool running = GetExitCodeProcess(process, &code) && code == STILL_ACTIVE;
    if (running && QueryFullProcessImageNameA(process, 0, path, &size)) name.assign(path, size);
    CloseHandle(process);
    name = name.substr(name.find_last_of("/\\") + 1);
    if (name.size() > 4 && _stricmp(name.c_str() + name.size() - 4, ".exe") == 0) name.resize(name.size() - 4);
#else
    if (kill(pid, 0) != 0) return "";
    std::ifstream comm("/proc/" + std::to_string(pid) + "/comm");
    if (!comm) return "?";   // not Linux: the id is all we have
    std::getline(comm, name);
#endif
    return name;
}

bool SameName(const std::string& a, const std::string& b) {
#ifdef _WIN32
    return _stricmp(a.c_str(), b.c_str()) == 0;
#else
    // Linux keeps only the first 15 characters of a program's name.
    return a.substr(0, 15) == b.substr(0, 15);
#endif
}

struct Lock {
    int pid = 0;
    std::string name, root;
};

Lock ReadLock(const fs::path& file) {
    Lock lock;
    std::ifstream in(file);
    std::string line;
    if (!std::getline(in, line)) return lock;
    try { lock.pid = std::stoi(line); } catch (...) { return Lock{}; }
    std::getline(in, lock.name);
    std::getline(in, lock.root);
    return lock;
}

}  // namespace

bool MapViewerModel::ClaimLock(int pid, const std::string& name, const ProcessCheck& processAlive) {
    const fs::path lock = fs::u8path(m_Dir) / "viewer.lock";
    const Lock holder = ReadLock(lock);
    const bool sameRoot = holder.root.empty() || holder.root == m_Root;   // no root: written before roots were kept
    if (holder.pid > 0 && holder.pid != pid && sameRoot && processAlive(holder.pid, holder.name)) return false;
    std::error_code ec;
    fs::create_directories(lock.parent_path(), ec);
    std::ofstream(lock) << pid << '\n' << name << '\n' << m_Root << '\n';
    m_LockPid = pid;
    TakeRequest();   // one left from an earlier run
    return true;
}

void MapViewerModel::ReleaseLock() {
    if (m_LockPid == 0) return;
    const fs::path lock = fs::u8path(m_Dir) / "viewer.lock";
    if (ReadLock(lock).pid == m_LockPid) {   // another game's viewer may have it by now
        std::error_code ec;
        fs::remove(lock, ec);
    }
    m_LockPid = 0;
}

void MapViewerModel::WriteRequest(const std::string& map) const {
    // Renamed into place, so the viewer never reads half a name.
    const fs::path request = fs::u8path(m_Dir) / "viewer.request", tmp = fs::u8path(m_Dir) / "viewer.request.tmp";
    std::error_code ec;
    fs::create_directories(request.parent_path(), ec);
    std::ofstream(tmp) << map << '\n' << m_Root << '\n';
#ifdef _WIN32
    AllowSetForegroundWindow(ASFW_ANY);   // Windows lets another program come to the front only if the one in front says so
#endif
    fs::rename(tmp, request, ec);
}

bool MapViewerModel::RequestPending() const {
    std::error_code ec;
    return fs::exists(fs::u8path(m_Dir) / "viewer.request", ec);
}

std::optional<std::string> MapViewerModel::TakeRequest() {
    const fs::path request = fs::u8path(m_Dir) / "viewer.request";
    std::string map, root;
    if (std::ifstream in(request); in) {
        std::getline(in, map);
        std::getline(in, root);
    } else {
        return std::nullopt;
    }
    if (!root.empty() && root != m_Root) return std::nullopt;   // for another game's viewer
    std::error_code ec;
    fs::remove(request, ec);
    return map;
}

bool MapViewerModel::ViewerProcessAlive(int pid, const std::string& name) {
    const std::string running = ProcessName(pid);
    if (running.empty()) return false;
    if (running == "?") return true;
    if (name.empty()) return running.rfind("RPGEngine", 0) == 0;
    return SameName(running, name);
}

std::string MapViewerModel::CurrentProcessName() { return ProcessName(CurrentProcessId()); }

int MapViewerModel::CurrentProcessId() {
#ifdef _WIN32
    return static_cast<int>(GetCurrentProcessId());
#else
    return static_cast<int>(getpid());
#endif
}
