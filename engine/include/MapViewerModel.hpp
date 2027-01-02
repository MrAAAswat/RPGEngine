#pragma once
// The map viewer's logic without its window (MapViewer draws it): the picture
// of one map, redrawn when a file it depends on changes; what is under the
// mouse; and the two small files that keep it to one window.
#include "AssetRegistry.hpp"
#include "EditJournal.hpp"
#include "FallbackImages.hpp"
#include "FriendlyErrors.hpp"
#include "GameEditor.hpp"
#include "MapChecks.hpp"
#include "MapDocument.hpp"
#include "MapEditor.hpp"
#include "MapPreview.hpp"
#include "NewMap.hpp"
#include "NpcEditor.hpp"
#include "SpriteImport.hpp"
#include "WarpEditor.hpp"
#include "ZoneEditor.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class MapViewerModel {
public:
    // mapviewDir: where viewer.lock and viewer.request go.
    MapViewerModel(std::string resourceRoot, std::string mapviewDir);

    // The maps on disk now, without the ones MapGenerator makes.
    std::vector<std::string> Maps() const;
    // Shows `map`. If there is no such map, keeps the current one, says so in
    // statusLine and returns false.
    bool Open(const std::string& map);
    // Redraws if a file the picture depends on changed; true if one did. If a
    // file is broken (perhaps half-written), the last good picture stays and
    // Problems() says why.
    bool Poll();
    // Draws again after `options` changed.
    void Redraw();

    const Rgba& Picture() const { return m_Picture; }
    // What of Picture() was drawn again since the last call: nothing (w = 0), a
    // part, or (no value) all of it, perhaps at another size. After an edit only
    // what it changed is drawn again (MapPreview::ChangedPart).
    std::optional<MapPreview::PixelRect> TakeRedrawn();
    const Scene& CurrentScene() const { return m_Scene; }
    int Generation() const { return m_Generation; }   // goes up each time the files are read again
    const std::vector<Diagnostic>& Problems() const { return m_Problems; }
    // The map's two CSVs, the data files, and every image on the map; sorted.
    std::vector<std::string> Dependencies() const;
    // "x 23, y 42 | ground 4 Concrete.png | prop 562 NTUT BUILDING7, 12x8 cells, solid", then a line for each
    // warp here, each prop whose art reaches here, and the cells its art covers; "" outside the map.
    std::string HoverText(int x, int y) const;
    // The footprint to outline for a cell: of the prop placed there, else of the front one whose art
    // covers it. id 0 if there is none.
    Footprint FootprintAt(int x, int y) const;
    // The cell at a pixel of Picture(); may be outside the map.
    glm::ivec2 CellAtPixel(float px, float py) const;

    RenderOptions options;
    bool showCamera = false;  // hovering also says what the game's screen shows from there
    bool simple = false;      // simple mode: hover text and status lines without ids or file names
    std::string statusLine;   // "redrawn 0.12 s after NTUT_props.csv changed"

    // ---- Editing ----

    // "" if it can be edited; else why not. The picture must show the files as
    // they are: while one is half-written, the last good picture stays up. A
    // Resources folder that a build copied (it has a .copied-by-build file) is
    // not edited unless editCopy is set: the next build would overwrite it.
    std::string WhyNotEditable() const;
    bool editCopy = false;
    // Writes `edit` to its layer's CSV and draws it. False, with the reason in
    // statusLine, if nothing was written.
    bool Do(const MapEdit& edit);
    bool Undo();      // the last step, of whichever layer
    bool Redo();
    bool UndoAll();   // back to the CSVs as they were read
    // This map's steps, oldest first: what each did (its status words), and
    // whether it is done (else Redo would do it again).
    struct Step {
        std::string what;
        bool done = true;
    };
    std::vector<Step> History() const;
    // Undoes or redoes steps until `done` of them are done; false if one can't be (statusLine says why).
    bool StepTo(size_t done);
    bool CanUndo() const;
    bool CanRedo() const;
    // Adds the form's prop or tile to its data file, or changes it, and gives
    // the form its id; undo takes it back. False, with the reason in statusLine, if it didn't.
    bool Save(AssetForm& form);
    std::string Problem(const AssetForm& form) { return AssetRegistry::Problem(form, m_Catalog, m_Images); }
    // Makes a map's two CSVs; Open shows it.
    bool Create(const NewMap& map);

    // ---- People (npcs.json) ----

    // Adds `entry` (an npcs.json entry without an id: NpcEditor::NewEntry or LikeThis) with a
    // free id and places it in `cell`: both files in one undo step. Its id goes to `id`.
    bool PlacePerson(const nlohmann::ordered_json& entry, glm::ivec2 cell, int* id = nullptr);
    // NPC `id`'s entry in npcs.json as it is now; null if there is none.
    nlohmann::ordered_json NpcEntry(int id);
    std::vector<std::string> NpcWarnings(int id);   // NpcEditor::Warnings, with this game's pictures
    std::vector<std::string> Sprites() const;       // what a person can look like
    // The files in npcs/ of the game's folder and the folders it takes pictures from.
    std::vector<std::string> SpriteFiles() const;
    // Copies the plan's pictures into the game's npcs/ folder: one undo step (phase 34).
    bool ImportSprites(const SpriteImport::Plan& plan, const std::string& name);
    // A PNG anywhere, as the game would see it, and its pixels: for importing pictures.
    SpriteImport::Picture PictureOf(const std::string& file);
    Rgba PictureArt(const std::string& file);
    // A problem's text in plain words (FriendlyErrors), with people called by their names.
    std::string Plain(const std::string& message) const;
    std::string Plain(const Diagnostic& problem) const;   // one of Problems()
    // Changes one field of NPC `id` in npcs.json (null removes it): one undo step.
    bool SetNpcField(int id, const std::string& field, const nlohmann::ordered_json& value);
    // What the person always says becomes the question of a conversation with two answers
    // (DialogueEditor::NewChoice), which they have from now on: both files in one undo step.
    bool LetThemChoose(int id, std::string* conversation = nullptr);

    // ---- The game itself (game.json): only for a game made without C++ ----

    // Whether its folder has (or had, since it was opened) a data/game.json.
    bool HasGame() const { return m_HasGame; }
    // What game.json says; while it can't be read, what it said before.
    const GameFile& Game() const { return m_GameFile; }
    std::string WhyNotGame() const;   // why it can't be changed here; "" if it can
    // Where a new game starts on this map; (-1, -1) if not here.
    glm::ivec2 StartHere() const;
    std::string WhyNotStart(int x, int y) const;   // why it can't start there; "" if it can
    std::string StartHint(int x, int y) const;     // what "The game starts here" would do on that cell, or why not
    // One undo step each; false, with the reason in statusLine, if it can't be done. True, and no
    // step, if the file says so already.
    bool SetStart(int x, int y);           // a new game starts on this cell of this map
    bool SetGame(const GameEditor::Change& change);   // its title, bag and money
    std::string WindowTitle() const;       // "Studio: Two Rooms - Kitchen"

    // Draws the map at a moment of the story (StoryState::Test); empty: every NPC, as its texture.
    void SetStory(MapPreview::StoryHolds holds);

    // ---- Warps: one end is clicked, then the other, perhaps in another map ----

    // The end a click on this map's cell means.
    WarpEnd WarpEndAt(glm::ivec2 cell, bool landing) const;
    // The first end. Puts a door there if it has none (undo takes it away again).
    bool StartWarp(glm::ivec2 cell);
    // The other end: writes connections.txt. With `back` it is a door too and the
    // warp goes both ways; else it is where the player lands.
    bool FinishWarp(glm::ivec2 cell, bool back);
    void CancelWarp() { m_WarpFrom = {}; }
    const WarpEnd& WarpFrom() const { return m_WarpFrom; }   // map "" if none was started
    // Those that start or land in this map.
    std::vector<ContentTools::Warp> WarpsHere() const;
    bool RemoveWarp(const ContentTools::Warp& warp);   // and its way back

    // ---- Zones (zones.json): one undo step each; false, with the reason in statusLine, if nothing was written ----

    // Every map's zones, as zones.json has them now (the picture shows this map's).
    std::vector<Zone> AllZones();
    // The triggers that wait for zone `id`, as triggers.json has them now.
    std::vector<std::string> ZoneUsers(const std::string& id);
    bool AddZone(const Zone& zone);
    bool ChangeZone(const std::string& id, const Zone& to);   // moved or resized
    bool RenameZone(const std::string& from, const std::string& to);   // and in the triggers waiting for it
    bool RemoveZone(const std::string& id);
    // The point of the map at a pixel of the picture, in cells: 2.5 is the middle of cell 2.
    glm::vec2 PointAtPixel(float px, float py) const;

    // What names this map's cells by number, so that it can't grow to the left or the top; "" if nothing.
    std::string NamedBy() const { return simple ? FriendlyErrors::PlainNames(m_NamedBy, PlainWords()) : m_NamedBy; }
    // How far the cells moved since the last call, as the map grew (or an undo shrank it) at the left or the top.
    glm::ivec2 TakeShift() { return std::exchange(m_Shift, {0, 0}); }

    // Where else `id` is in a props layer, in every map, as "NTUT 12,54": not
    // cell `except` of this map. By map, then row and column.
    std::vector<std::string> PlacesOf(int id, glm::ivec2 except) const;
    // What prop `id` would cover in cell (x, y); id 0 outside the map.
    Footprint IfPlaced(int id, int x, int y);
    const MapCatalog& Catalog() const { return m_Catalog; }
    // The entry's picture, at most size x size pixels; and its art at full size. Both with the options' grade.
    Rgba Thumbnail(const CatalogEntry& e, int size);
    Rgba Art(const CatalogEntry& e);
    std::string LayerCsv(bool ground) const { return m_Root + "/maps/" + m_Map + (ground ? "_ground.csv" : "_props.csv"); }
    const std::string& Root() const { return m_Root; }   // the Resources folder

    // ---- One window ----

    // Is process `pid` running, as the program `name`? (Process ids are reused,
    // so the name is checked too.) Name "", from a lock written before names
    // were kept: any program whose name starts with RPGEngine.
    using ProcessCheck = std::function<bool(int pid, const std::string& name)>;
    // Writes viewer.lock with `pid`, the program's name and this Resources
    // folder; false if a viewer of the same folder that is still running has it.
    // A viewer of another game's folder doesn't stop this one.
    bool ClaimLock(int pid, const std::string& name, const ProcessCheck& processAlive);
    void ReleaseLock();   // only if the lock is still this object's
    // Asks the open viewer of this Resources folder to come to the front and show `map` ("": the one it shows).
    void WriteRequest(const std::string& map) const;
    bool RequestPending() const;
    std::optional<std::string> TakeRequest();   // what was asked of this folder's viewer, once; nothing if nothing was
    static bool ViewerProcessAlive(int pid, const std::string& name);
    static int CurrentProcessId();
    static std::string CurrentProcessName();   // as ViewerProcessAlive compares it

private:
    using FileTimes = std::map<std::string, std::filesystem::file_time_type>;
    FileTimes ReadTimes(const std::vector<std::string>& files) const;
    void Rebuild();
    void RedrawPart(const MapPreview::PixelRect& part);
    std::vector<Diagnostic> ReadGame();   // game.json into m_GameFile, and its problems
    bool WriteGame(const std::string& text, const std::string& done);
    FriendlyErrors::Words PlainWords() const;   // people and things as the palette calls them
    // The files the catalog, the grade and the warps are read from.
    std::vector<std::string> DataInputs() const;
    std::string CellText(int x, int y) const;
    std::string SimpleCellText(int ground, int id, int x, int y) const;   // simple mode's: names, no ids
    // One map being edited. Each layer knows its own steps; `order` says which
    // layer each step of the map was in, so that undo goes back through both. A
    // step that made the map bigger is in both layers, and moved the cells by `shift`.
    // A step of a whole file (a data file, connections.txt) is in the journal; `journal` is its id.
    struct Turn {
        bool ground = false, both = false;
        glm::ivec2 shift{0, 0};
        int journal = 0;
        bool cell = false;   // a journal step that also changed the props layer (a new person placed)
    };
    struct Edits {
        MapDocument props, ground;
        std::vector<Turn> order;
        size_t done = 0;
        MapDocument& Layer(bool isGround) { return isGround ? ground : props; }
        const MapDocument& Layer(bool isGround) const { return isGround ? ground : props; }
    };
    // Writes whole files as one step of this map's undo.
    bool WriteFiles(const std::vector<EditJournal::Write>& writes, const std::string& done);
    bool WriteZones(const ZoneEditor::Edit& edit);
    // Reads again the whole files that changed outside; their steps end.
    void SyncJournal();
    // Drops the turns from `edits.done` on; the journal's redo goes too if one of them was in it.
    void ForgetRedo(Edits& edits);
    bool StepJournal(const Turn& turn, bool undo);
    // False, with the status, if a step can't be taken back or again because the
    // cells' numbers are used by now.
    bool MayShift(size_t first, size_t last);
    bool DoBigger(Edits& edits, const MapEdit& edit, const std::string& done);
    // Undoes or redoes a step of both layers, or neither.
    SafeFile::Result StepBoth(Edits& edits, bool undo, std::string& what, std::string& error);
    // Keeps a copy before the layer's first change; adds where to `done`. False, with the status, if it can't.
    bool CopyFirst(Edits& edits, bool ground, std::string& done);
    void SyncLayer(Edits& edits, bool ground);
    // Writes `text` to mapview/backup/<name>_<date>_<time>.<ending>.
    bool KeepCopy(const std::string& name, const std::string& ending, const std::string& text, std::string& where) const;
    // Shows the result of a write; `done` is the status if it worked.
    bool AfterWrite(SafeFile::Result result, bool ground, const std::string& done, const std::string& error);

    std::string m_Root, m_Dir, m_Map;
    MapCatalog m_Catalog;
    ColorGrade m_Grade;
    FallbackImages m_Images;
    Scene m_Scene;
    Rgba m_Picture;
    std::vector<Diagnostic> m_Problems;
    FileTimes m_Times;
    std::map<std::string, Edits> m_Edits;             // by map
    std::string m_OldPicture;                         // the file that keeps the picture from being current; "" if it is
    EditJournal m_Journal;                            // data files and connections.txt
    std::string m_NamedBy;
    std::vector<ContentTools::Warp> m_Warps;          // all of connections.txt
    WarpEnd m_WarpFrom;
    glm::ivec2 m_Shift{0, 0};
    bool m_StepsLost = false;                         // an outside change ended a map's undo steps
    std::map<int, std::vector<glm::ivec2>> m_Covers;  // for IfPlaced
    int m_LockPid = 0;
    int m_Generation = 0;
    MapPreview::StoryHolds m_Holds;
    bool m_BuildCopy = false;                         // the root has a .copied-by-build file
    bool m_HasGame = false;
    GameFile m_GameFile;
    std::string m_GameBroken;                         // why game.json can't be changed now ("" if it can)
    // What the data files gave when m_Catalog, m_Grade and m_Warps were read;
    // while those files don't change, a rebuild uses them as they are.
    bool m_HaveData = false;
    using FileBytes = std::map<std::string, std::optional<std::string>>;   // no value: the file wasn't there
    FileBytes m_DataBytes;                            // DataInputs() then
    std::string m_DataBroken;                         // the data file that wasn't whole JSON then ("" if none)
    std::vector<Diagnostic> m_DataProblems;           // what was wrong in them then, located
    std::unique_ptr<MapChecks::MapSet> m_MapSet;      // the other maps, read through m_Catalog
    RenderOptions m_PictureOptions;                   // what m_Picture was drawn with
    bool m_RedrawnAll = true;                         // for TakeRedrawn
    MapPreview::PixelRect m_Redrawn;
};
