# RPGEngine Studio (phase 44) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:subagent-driven-development. Steps use checkbox (`- [ ]`) syntax.

**Goal:** A program somebody opens to make, edit, play and export a game, with no C++ and no terminal; every button is also a command.

**Architecture:** `game.json` (read by the pure `GameFile`) replaces a game's C++ class through `DataGame`. Two programs are made from `main.cpp` and `DataGame`:
`RPGEngineStudio` (start screen, and `--game FOLDER` with every tool of today) and `RPGEnginePlayer` (only the game beside it). `GameFolder`, `GameExport` and
`RecentGames` are plain headless classes; `StartScreen` is an ImGui tool window over them that starts the Studio again for each game.

**Tech Stack:** C++17, CMake, SDL2, ImGui, nlohmann/json, googletest, all as in the repo.

**Spec:** `docs/superpowers/specs/2026-12-29-phase44-front-door-design.md` (binding; read it).

## Global Constraints

- CLAUDE.md's rules. No new warnings. `PTSD/` untouched. The engine names no game. The Finals and Lost Property: every picture and test as before.
- Data files are read with `Fields`; errors name file and field. JSON is changed with `JsonEdit`, files written with `SafeFile`/`EditJournal`.
- Paths are UTF-8 strings, `fs::u8path`/`u8string`. Every new program calls `rpgengine_utf8`.
- The Studio never deletes or overwrites somebody's files. A failed New or Export leaves nothing half made.
- Exit codes: 0 done, 1 problems, 2 wrong options. A tool's stdout is only its output.
- `saves`: 1-60 of `a-z 0-9 -`, ending in `-` and four random characters when the Studio makes it (`the-old-library-3f9a`).
- Each fault or feature its own commit, with a test that failed before it. Commits end with the Co-Authored-By line.

## Review Focus

1. A title with letters a file name can't have, only such letters, `CON`, a dot at the end, or Chinese: New and Export make a sensible folder. (T2, T3)
2. The goal is inside the game's own folder, or the game's folder can't be written: a sentence, nothing half made. (T2, T3)
3. A game folder was moved, renamed or its drive is gone: the list says so, nothing crashes. (T4)
4. `game.json` is broken while the editor is open, or its start map was renamed: the editor stays usable and says what is wrong. (T5)
5. Paths typed relative to the caller's folder with `--game`: `--script`, `--out`, `--screenshot`, `--to`. (T1, T3)

## Order

T1 first. Then T2, T3 and T5 side by side in worktrees of their own (they share only `engine/files.cmake`, `main.cpp`'s command table and docs). Then T4, then T6.

---

### Task 1: `game.json`, the Studio and the player

**Files:** create `engine/{include,src}/GameFile.{hpp,cpp}`, `games/data/{DataGame.cpp,CMakeLists.txt}`, `engine/{include,src}/StudioArgs.{hpp,cpp}`,
`tests/{GameFileTest,StudioArgsTest}.cpp`, `tests/PlayerFolder.cmake`, `games/sample/Resources/data/game.json`, `tests/play/behaviour/Resources/data/game.json`;
delete `games/sample/{SampleGame.cpp,CMakeLists.txt}`; modify `CMakeLists.txt`, `tests/CMakeLists.txt`, `engine/files.cmake`, `main.cpp`, `ResourcePaths`, `ProcessLauncher`,
`MapViewer.cpp`, `StoryPanel.cpp`, `MapChecks`, `ContentTools.cpp`, `.github/workflows/ci.yml`.

**Produces:**
```cpp
struct GameFile { std::string title, saves; StartPosition start; bool bag = true, money = true;
    static GameFile Parse(const nlohmann::json&, std::vector<std::string>& errors);            // "game.json: title: is missing"
    static GameFile Load(const std::string& resources, std::vector<std::string>& errors);      // <resources>/data/game.json
    static bool Exists(const std::string& resources);
    static bool SavesOk(const std::string& saves); };
namespace StudioArgs { struct Call { std::string game; std::vector<std::string> args; std::string error; };
    // Takes --game out of `args` and makes every path in them absolute from `caller`; --script without --out gets caller/playtest/<name>.
    Call Read(const std::vector<std::string>& args, const std::string& caller);
    // The Resources folder of what was given (the game's folder or its Resources); "" and `error`.
    std::string ResourcesOf(const std::string& folder, std::string& error); }
void ProcessLauncher::SetSelfArguments(std::vector<std::string>); std::vector<std::string> ProcessLauncher::SelfArguments();  // {"--game", folder}
std::vector<Diagnostic> MapChecks::StartErrors(MapSet&);   // no such map, outside it, a cell nobody can stand on
```

- [ ] Tests `GameFileTest`: the spec's example parses; missing `title`, `saves`, `start`, `start.map`; every field with a wrong type is named; `saves` `"../x"` and `""` refused; `bag`, `money` default true.
- [ ] `StudioArgsTest`: `Read({"--game","g","--script","a.play"}, "/c")` gives game `/c/g`, `--script /c/a.play --out /c/playtest/a`; `--screenshot`, `--out`, `--import`, `--overlay-shot`, `--to` and positional paths of `--check`, `--schema`, `--story-report`, `--story-scripts`, `--compare-dumps` too; a map's name stays a name; `--game` without a value is an error. `ResourcesOf` takes both folders, and refuses one without `game.json` in words.
- [ ] `StartErrors` tests in `MapChecksTest`; it joins `CheckAll` for every game, and a schema `game.schema.json` joins `AllSchemas`.
- [ ] `DataGame` (`MakeGame` reads `game.json`; its errors come from `SetUp`, so `--check` prints them).
- [ ] `rpgengine_add_executable(NAME GAME [KIND studio|player])` defines `RPGENGINE_STUDIO`/`RPGENGINE_PLAYER` for `main.cpp`. Both programs: `ptsd-assets/` copied beside them, only their own folder searched for shaders and `Resources/`, on Linux `-static-libstdc++ -static-libgcc`. Player: `WIN32_EXECUTABLE`; takes only `--script`, `--out`, `--hidden`, `--window` and nothing else. Studio: `FreeConsole` when it is alone on its console.
- [ ] `--game`: `RPGENGINE_RESOURCE_DIR` set to its Resources, the working directory to its folder, `RPGENGINE_USER_DIR` to `mapview/saves` there unless a script or the environment says otherwise. Play from here and Play this situation pass `SelfArguments()`. Without `--game`, tools that need a game say so (exit 2); no arguments at all: `RunStartScreen` (T4; until then a message).
- [ ] A game that can't start: `SDL_ShowSimpleMessageBox` with the problems (with `--script`: stderr only), exit 1.
- [ ] The sample and `tests/play/behaviour/` run as `RPGEngineStudio --game FOLDER ...` (CI, tests, CLAUDE.md); `RPGEngineSample` goes.
- [ ] `PlayerFolder.cmake`: the player, shaders and a game put in `Café 中文`, run by a script from another working directory: passes; without shaders: fails and names them.
- [ ] Every test, play, behaviour script and picture as before.

### Task 2: the starter and `--new`

**Files:** `games/starter/` (`Resources/`, `tools/draw_art.py`, `starter.play`), `engine/{include,src}/GameFolder.{hpp,cpp}`, `tests/GameFolderTest.cpp`, `main.cpp`, `ResourcePaths`, the menus' fonts.

**Produces:**
```cpp
namespace GameFolder { std::string FileNameFor(const std::string& title);   // "" if nothing usable is left
    std::string NewSaves(const std::string& title, unsigned random);
    std::string Problem(const std::string& folder, const std::string& title);        // why New would be refused, "" = fine
    std::string New(const std::string& starter, const std::string& folder, const std::string& title, unsigned random);   // "" = made, else why not
    std::string Documents(); }                                                       // the place New proposes
std::string ResourcePaths::Font(const std::string& kind);   // "text", "menu": Fonts/<kind>.ttf, else today's file
```

- [ ] `GameFolderTest`: a new folder has the title, a fresh `saves`, passes `GameFile::Load`; two with one title differ in `saves`; a non-empty folder refused and untouched; an empty one used; a parent that is a file refused with nothing left; `FileNameFor("A: B?")` is `A B`, of `CON` isn't `CON`, of `...` is `""`, of `圖書館` is itself.
- [ ] Fonts: The Finals' dumps stay SAME. The starter's font is OFL or CC0, its licence beside it, checked for `é ü ñ` and in every menu.
- [ ] The starter: two rooms, a door both ways, a person with a line, a tune, some props, people and tiles in the palette; nothing of Lost Property's words or coloured looks. `--check`: exit 0, no warnings. `starter.play` walks to the person, talks, goes through the door, opens each menu; look at its pictures.
- [ ] `--new FOLDER [--title T]` (title: the folder's name).

### Task 3: `--export`

**Files:** `engine/{include,src}/GameExport.{hpp,cpp}`, `tests/GameExportTest.cpp`, `tests/ExportedGame.cmake`, `main.cpp`, `licences/`.

**Produces:**
```cpp
namespace GameExport { struct From { std::string resources, program, shaders, licences; };
    struct Result { std::string folder, error; std::vector<std::string> notes; };
    Result Export(const From&, const GameFile&, const std::string& into);
    std::vector<std::string> UsedFrom(const std::string& resources); }   // relative paths taken from assets-from.txt's folder
```

- [ ] `GameExportTest`: the folder holds the program under the title, `Resources/`, shaders, `READ ME.txt`, licences; not `mapview/`, `assets-from.txt`, `.copied-by-build` or other dot files; what `assets-from.txt` gave is copied in; a second export is `T 2`, the first untouched; a goal inside the game's folder refused; a copy that fails leaves nothing.
- [ ] `--export FOLDER --to OUT [--anyway]`: `--check` first (problems: exit 1, nothing made, unless `--anyway`); prints the folder. A Debug program: a note that it is large and slow.
- [ ] `ExportedGame.cmake`: the sample exported from a copy in `Café 中文`, the copy deleted, the export run by a script from another place: passes, and its log names its own folder.

### Task 4: the start screen

**Files:** `engine/{include,src}/{RecentGames,StartScreen,FolderDialog}.{hpp,cpp}`, `tests/RecentGamesTest.cpp`, `ProcessLauncher`, `main.cpp`. **Consumes:** all above.

**Produces:** `RecentGames` (`Load`, `Add` to the front, `Remove`, `All`: folder, title, problem; `SameSaves(folder)`), `ProcessLauncher::Job` (start a program, `Done()`, its exit code and output), `int RunStartScreen(const Shot&)`, `--screenshot FILE [--form new|export|mend]`.

- [ ] `RecentGamesTest`: order, no doubles, a gone folder kept with "can't be found", a broken `studio.json` kept as a copy and begun again, a copied game found by its `saves`.
- [ ] The screen as sketched in the spec, following `impeccable`; New, Open, Edit, Play, Export (Export anyway), Take off list, Mend, saves of its own for a copy, a folder dropped on it, keyboard use.
- [ ] Edit passes `--simple` when the game has no `mapview/studio.ini`. Titles in any letters with the system's font.
- [ ] Screenshots of each state, looked at, at 1280x720 and 640x400.

### Task 5: the editor's two additions

**Files:** `engine/{include,src}/GameEditor.{hpp,cpp}`, `tests/GameEditorTest.cpp`, `MapViewerModel`, `MapViewer`, `EditorShell`, `MapPreview`.

**Produces:** `GameEditor::WithStart(text, StartPosition)`, `WithTitle(text, title)`, `WithMenu(text, bag, money)` (pure, through `JsonEdit`); `MapViewerModel::SetStart(x, y)`, `SetGame(GameFile)`.

- [ ] Right-click: **The game starts here**, only when the game has a `game.json`; one undo step; refused on a blocked cell or a door, with the reason; the map marks the start.
- [ ] **Game...** in the menu bar: title, bag, money; the same undo. Nothing else in `game.json` changes, byte for byte.
- [ ] A start map that doesn't exist: `--map-view` without a map opens the first map and Problems names it. After the start changes, the checks use the new one.

### Task 6: packaging, documents, acceptance

- [ ] Install component `studio`: `RPGEngineStudio`, the player, `starter/`, `ptsd-assets/`, licences; `cpack` makes its own zip beside The Finals'; CI uploads it as an artifact, never to a release. The Finals' zip as before.
- [ ] A Release Studio from the zip, run away from the source tree: New, Play by script, Export, the export played; sizes recorded.
- [ ] README's first page, `docs/CONTENT.md` "Make a game", CLAUDE.md, the plan's row, what is left. CI on both systems (after the owner allows a push).
- [ ] Whole-branch review by a fresh reviewer, one fix wave.
