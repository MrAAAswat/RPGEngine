# Map Preview and Map Viewer (phase 4.7) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a person editing a map CSV in VS Code see the map as the game draws it: a headless `RPGEngine --map-image` / `--map-palette` command, and an engine window `RPGEngine --map-view` that redraws when the map or its data changes and shows what is under the mouse.

**Architecture:** Pure, headless engine pieces in `RPGEngineCore` (`Raster`, `MapCatalog`, `MapLayout`, `DepthOrder`, `MapPreview`, `CommandLine`, `MapViewerModel`) do all the work and are unit-tested against fixtures and the real `Resources/`. `PngIO` is the only SDL_image code; `MapViewer` is a thin ImGui/GL window that shows a `Raster` as a texture. The game's own code (`Map`, `Prop`, `Character`, `NPC`) is **not touched** in this phase; parity is kept by golden tests that cite the game's lines (phase 4.8 adds the live check).

**Tech Stack:** C++17, PTSD (SDL2, SDL2_image, OpenGL, Dear ImGui), nlohmann/json, googletest, CMake + MinGW.

**Spec:** `docs/superpowers/specs/2026-12-14-map-editing-design.md` (read §0–§7, §6b, §11 before starting; section numbers below refer to it).

## Global Constraints

- Branch `phase4.7/map-preview`; one PR to `origin` (`MrAAAswat/RPGEngine`) at the end. Commit after each task; push only when the owner says so.
- Do not edit `PTSD/`. No new warnings (a clean build has exactly 3, in `MapGenerator.cpp`). All existing tests and play scripts stay green.
- Every new `.cpp`/`.hpp` goes in `files.cmake` (`SRC_FILES`, `INCLUDE_FILES`); every new test file in `TEST_FILES`.
- New code is engine code: no detective or Pokémon names; it takes the resource root and layers as parameters (`ResourcePaths::Root()` is cached once per process, `ResourcePaths.cpp:119-121`).
- Content errors name file and field: `props.json: prop 7: offsetX: must be a number`. Map diagnostics use `path:line:col: error|warning: message`, path relative to the current folder when inside it, else absolute, always `/`.
- Coordinates in every message and overlay are 0-based `x, y`; map messages add `line L, field F` (1-based).
- Placement constants come from `GameConfig` (`SCALE` 4, `EFFECTIVE_TILE_SIZE` 63.9, `CAMERA_START_X/Y` −288/288); never re-type the numbers.
- Formatting: root `.clang-format` for new code; don't reformat untouched lines.
- Build/test commands (Git Bash, repo root): `cmake --build build -j4` then `./build/tests/RPGEngineTests.exe --gtest_filter='<Suite>.*'`; full run `ctest --test-dir build/tests --output-on-failure`.

## Review Focus

1. **A map CSV that is mid-edit** (trailing comma, empty line, a half-typed `56`, a non-number like `5a`): `--map-image` and the viewer must report `line:col` errors and still draw everything else, never crash or show nothing. → tests in Task 5 (`MapPreviewTest.BrokenCellsAreReportedAndTheRestDraws`) and Task 9 (`MapViewerModelTest.ParseErrorKeepsLastGoodPicture`).
2. **Paths with spaces and backslashes** (`C:\Users\me\My Maps\Resources\maps\NTUT_props.csv`, as VS Code's `${file}` gives on Windows): target detection must strip the folder and suffix. → `MapCommandTest.TargetFromWindowsPathWithSpaces` in Task 7.
3. **An id of a big prop near the map's top or left edge**: the sprite overflows the map rectangle; the canvas must grow so nothing is cut off. → `MapRenderTest.CanvasGrowsForOverflowingSprite` in Task 6.
4. **A map whose two layers differ in size** (the error the game already rejects): report it, draw the overlap. → `MapPreviewTest.LayerSizeMismatchIsAnErrorAndStillDraws` in Task 5.
5. **The viewer opened twice, or a stale lock file left after a crash**: the second launch switches the open window; a stale lock is ignored. → `MapViewerModelTest.StaleLockIsIgnored`, `RequestIsConsumedOnce` in Task 9.

---

### Task 1: `Raster` — pure RGBA drawing with a 3×5 font and the grade

**Files:**
- Create: `include/Raster.hpp`, `src/Raster.cpp`
- Test: `tests/RasterTest.cpp`
- Modify: `files.cmake`

**Interfaces:**
- Produces (namespace-free, used by every later task):
  ```cpp
  struct Rgba { int w = 0, h = 0; std::vector<uint32_t> px; // 0xAARRGGBB, row-major, top row first
      static Rgba Blank(int w, int h, uint32_t fill = 0);
      uint32_t At(int x, int y) const; };                        // 0 outside
  namespace Raster {
  void Blit(Rgba& dst, const Rgba& src, int x, int y, int scale);  // nearest, alpha-over, clipped
  void Fill(Rgba& dst, int x, int y, int w, int h, uint32_t argb); // alpha-over
  void Hatch(Rgba& dst, int x, int y, int w, int h, uint32_t argb, int spacing = 3);  // "\" diagonals
  void Outline(Rgba& dst, int x, int y, int w, int h, uint32_t argb);
  void DashedOutline(Rgba& dst, int x, int y, int w, int h, uint32_t argb);
  void Line(Rgba& dst, int x0, int y0, int x1, int y1, uint32_t argb);
  void Ring(Rgba& dst, int cx, int cy, int r, uint32_t argb);
  int  Text(Rgba& dst, int x, int y, const std::string& s, uint32_t argb, int scale = 1); // returns width; 3x5 glyphs + 1px gap; lower-case drawn upper; unknown → '?'
  void ApplyGrade(Rgba& img, const ColorGrade& g);   // NONE: unchanged; NOIR: gray = g.Gray(r,g,b), rgb = gray*tint, alpha kept; no vignette
  }
  ```

- [ ] **Step 1: Write failing tests** `RasterTest`: `BlitScale1/2/3/4LandsOnExpectedPixels` (a 2×1 red/green src at (1,1) scale 3 → `dst.At(1..3,1..3)` red, `At(4..6,1..3)` green, `At(0,0)==0`); `BlitIsClipped` (src at (−1,−1) into a 2×2 dst, no crash, `At(0,0)` set); `AlphaOver` (50% white over opaque black → 0xFF7F7F7F ±1); `HatchAndOutlinePixels` (4×4 outline: corners and edges set, `At(1,1)==0`); `EveryGlyphIs3x5` (for each of `0-9 A-Z ?>.,-:` draw at (0,0) into blank 5×6 and assert no pixel at x≥3 or y≥5, and at least one pixel set); `TextWidth` (`Text("AB") == 7`); `ApplyGradeMatchesColorGradeGray` (one pixel (200,100,50): NOIR result r == round(255·Gray·tint[0]), alpha unchanged; NONE unchanged).
- [ ] **Step 2:** `cmake --build build -j4` → FAIL (no `Raster.hpp`).
- [ ] **Step 3: Implement** in `src/Raster.cpp`; the font is a `static const uint16_t` per glyph (15 bits, row-major), nothing else is pinned.
- [ ] **Step 4:** `./build/tests/RPGEngineTests.exe --gtest_filter='RasterTest.*'` → all PASS; full `ctest` green.
- [ ] **Step 5: Commit** `git add include/Raster.hpp src/Raster.cpp tests/RasterTest.cpp files.cmake && git commit -m "Add Raster: headless RGBA drawing, 3x5 font, CPU colour grade"`

---

### Task 2: `PngIO` — load, check the game can draw it, save atomically

**Files:**
- Create: `include/PngIO.hpp`, `src/PngIO.cpp`, `tests/fixtures/png/{gray8,rgb5,rgb4,rgba5}.png`
- Test: `tests/PngIOTest.cpp`
- Modify: `files.cmake`

**Interfaces:**
- Consumes: `Rgba` (Task 1).
- Produces:
  ```cpp
  struct LoadedImage { Rgba rgba; uint32_t sdlFormat = 0; std::string problem; bool ok = false; };
  class ImageSource { public: virtual ~ImageSource() = default;
      virtual const LoadedImage& Load(const std::string& absPath) = 0; };   // cached per path
  class PngIO : public ImageSource { public:
      const LoadedImage& Load(const std::string& absPath) override;  // SDL_image IMG_Load, no SDL_Init; cache key path+mtime; converts to ARGB8888 for rgba
      static std::string GameCanDraw(uint32_t sdlFormat, int width);  // "" = fine; pure
      static bool SavePng(const Rgba& img, const std::string& path, std::string& error); // writes path+".tmp", then one fs::rename
      static std::filesystem::file_time_type NewestMtime(const std::vector<std::string>& paths); // missing files ignored
  };
  ```
- `GameCanDraw` messages (exact): `"grayscale PNG: the game can't draw it (save it as RGB or RGBA)"` for `SDL_PIXELFORMAT_INDEX8`; `"RGB PNG <w> px wide: rows would be skewed in the game (save it with an alpha channel)"` for 24-bit formats when `w*3 % 4 != 0`; any format `Core::SdlFormatToGlFormat` rejects → `"pixel format <SDL_GetPixelFormatName> isn't supported by the game"`.

- [ ] **Step 1: Make fixtures** with this snippet (run once with the scratch venv; quote it in a comment at the top of `PngIOTest.cpp`): `Image.new("L",(5,5)).save("gray8.png"); Image.new("RGB",(5,5)).save("rgb5.png"); Image.new("RGB",(4,4)).save("rgb4.png"); Image.new("RGBA",(5,5)).save("rgba5.png")`.
- [ ] **Step 2: Write failing tests** `PngIOTest`: `RoundTripInTempDir` (save a 3×2 image with distinct pixels, load it back, equal `px`; afterwards `!exists(path+".tmp")`); `SaveReplacesExistingFile` (save twice with different content, second wins); `FixturesGiveTheExpectedProblems` (`gray8` → grayscale message, `rgb5` → skewed message with `5 px`, `rgb4` and `rgba5` → `""`); `FormatTableMatchesPtsd` (for every `SDL_PIXELFORMAT_*` value in a listed array: `GameCanDraw(f, 4).empty() == (Core::SdlFormatToGlFormat(f) != -1)`); `MissingFileIsAProblemNotACrash` (`ok == false`, `problem` contains the path).
- [ ] **Step 3:** build → FAIL.
- [ ] **Step 4: Implement**; `SavePng` uses `SDL_CreateRGBSurfaceWithFormatFrom(..., SDL_PIXELFORMAT_ARGB8888)` + `IMG_SavePNG` (as `src/AppPlaytest.cpp:92-95`).
- [ ] **Step 5:** `--gtest_filter='PngIOTest.*'` PASS on Windows; CI proves Linux. Full `ctest` green.
- [ ] **Step 6: Commit** `"Add PngIO: load and save PNGs headlessly, flag images the game can't draw"`

---

### Task 3: `MapCatalog` — one headless read of tiles, props, NPCs and items

**Files:**
- Create: `include/MapCatalog.hpp`, `src/MapCatalog.cpp`
- Test: `tests/MapCatalogTest.cpp`
- Modify: `files.cmake`

**Interfaces:**
- Produces:
  ```cpp
  enum class EntryKind { TILE, PROP, NPC, ITEM };
  struct CatalogEntry {
      EntryKind kind; int id; std::string label;         // comment / first dialogue line / item name / texture
      std::vector<std::string> images;                    // absolute paths; tiles/ props/ npcs/ (NPC: base path without _Dir) ; items from props/
      float drawScale;                                    // GameConfig::SCALE; items 3
      float offsetX = 0, offsetY = 0;                     // WORLD units: props offset*SCALE/3, NPC visualOffsetY*SCALE/3, tiles yOffset
      float baseZ; bool dynamicZ; bool walkable;
      bool npcVisible = true; nlohmann::json visibleIf;   // raw, null if none
      std::string facing = "Down"; std::string sightDirection; int sightRange = 0;
      std::string file; int line = 1, col = 1;            // where the id is in the JSON
  };
  class MapCatalog { public:
      static MapCatalog Load(const std::string& resourceRoot, std::vector<std::string>& errors);
      const CatalogEntry* Find(int id, bool groundLayer) const;   // groundLayer: tiles; else props/NPCs/items
      const std::vector<CatalogEntry>& Entries() const;
      static std::string NpcSprite(const std::string& base, const std::string& facing,
                                   const std::function<bool(const std::string&)>& exists); // returns "<base or Grant>_<Dir>.png" frame 0; "" if even Grant is missing
      bool StaticSolid(int groundId, int propId) const;  // Map::IsWalkable steps 1-3 (Map.cpp:580-603), inverted
      std::string root;
  };
  ```
- Values pinned: water tile `GameConfig::TILE_WATER_SOLID` → `tiles/Water1.png` (the one hard-coded case); prop `dynamicZ` default `true` (`Map.cpp:148`); NPC `zIndex` default 0.5, `dynamicZ` true (`Map.cpp:264-265`); item z 0.1, texture under `props/` (`Map.cpp:186`, `Item.cpp:12-16`); `{"type":"sequence"}` textures expand as `Map.cpp` does. Id location regex: `"id"\s*:\s*<id>(?![0-9.])`.

- [ ] **Step 1: Write failing tests** `MapCatalogTest`: `RealResourcesLoadWithoutErrors`; `InvisiblePropsHaveNoImages` (999, 990, 24); `WaterTileUsesWater1`; `ItemsAreScale3FromProps`; `PropOffsetIsWorldUnits` (fixture prop `offsetY 24` → `offsetY == 32`); `NpcOffsetIsWorldUnits` (`visualOffsetY 24` → 32); `BadFieldTypeNamesFileAndField` (fixture `"offsetX":"x"` → error `props.json: prop 7: offsetX: must be a number`); `SequenceTexturesExpand`; `IdLocationDoesNotMatchInsideLongerId` (fixture with ids 562 then 56 → 56's line is its own); `NpcSpriteCascade` (table over `exists` sets: all four; only Up → Down falls to Up; only Left → Right uses Left; none → `Grant_Down.png`; no Grant either → `""`), mirroring `NPC.cpp:305-335`; `StaticSolidTruthTable` (walkable tile + empty → false; water → true; walkable tile + 999 → true; + item id → true; + walkable prop (76 stairs) → false). Fixture roots are temp folders written by the test.
- [ ] **Step 2:** build → FAIL.
- [ ] **Step 3: Implement.** Read only the visual and solidity fields; unknown keys are ignored.
- [ ] **Step 4:** `--gtest_filter='MapCatalogTest.*'` PASS; full `ctest` green.
- [ ] **Step 5: Commit** `"Add MapCatalog: headless read of the map-facing fields of tiles, props, NPCs and items"`

---

### Task 4: `MapLayout` and `DepthOrder` — placement and draw order

**Files:**
- Create: `include/MapLayout.hpp`, `src/MapLayout.cpp`, `include/DepthOrder.hpp`, `src/DepthOrder.cpp`
- Test: `tests/MapLayoutTest.cpp`, `tests/DepthOrderTest.cpp`
- Modify: `files.cmake`

**Interfaces:**
- Consumes: `CatalogEntry` (Task 3).
- Produces:
  ```cpp
  struct WorldRect { float cx, cy, w, h; };          // centre, Y up, world units
  namespace MapLayout {
  glm::vec2 CellCentre(int x, int y);                // (CAMERA_START_X + x*EFFECTIVE_TILE_SIZE, CAMERA_START_Y - y*EFFECTIVE_TILE_SIZE)
  WorldRect Place(const CatalogEntry& e, int x, int y, int imageW, int imageH); // centre + offsets, size = image px * drawScale
  constexpr float CULL_MARGIN_PROPS = 6 * GameConfig::EFFECTIVE_TILE_SIZE;   // 383.4 (Map.cpp:532)
  constexpr float CULL_MARGIN_TILES = 2 * GameConfig::EFFECTIVE_TILE_SIZE;   // Map.cpp:516
  }
  struct Sprite { int id; EntryKind kind; int x, y; WorldRect rect; float baseZ; bool dynamicZ; float imageH; size_t order; };
  namespace DepthOrder {
  float PropZ(float base, float footY, int gridX, int gridY, float spriteH);   // verbatim Prop.cpp:63-88
  float CharacterZ(float base, float footY, float worldX, int gridY, float spriteH); // verbatim Character.cpp:66-94
  std::vector<size_t> MapOrder(const std::vector<Sprite>& sprites);  // indices, back to front, §3.3 keys
  std::vector<std::string> CheckPairs(const std::vector<Sprite>& sprites, const std::string& mapName); // §3.3 step 5 warnings, one per id pair
  }
  ```
- `MapOrder` keys exactly as spec §3.3 steps 1–3: static value `vi` → `(2i, order)`; dynamic in band `b` (count of static values `< zNear`) → `(2b−1, camera-free z)`; `zNear` uses `footY` = the sprite's own offset only, camera-free z uses `footY` = world centre y. NPCs use `CharacterZ`, props `PropZ`.

- [ ] **Step 1: Write failing tests.** `MapLayoutTest`: `CellCentreOrigin` (`(0,0) == (-288, 288)`); `CellPitch` (`CellCentre(10,0).x == -288 + 639` within 1e-3); `PropOffsetRaisesSprite` (entry offsetY 32 → `cy == 288 + 32`); `ItemRectIsThreeTimesImage` (16×16 item → `w == 48`); `TallPropOverCullMargin` (304-px image: `h/2 = 608 > CULL_MARGIN_PROPS`). `DepthOrderTest`: `PropZMatchesGameCode` and `CharacterZMatchesGameCode` (paste the game's bodies as local lambdas in the test, citing `Prop.cpp:63-88` / `Character.cpp:66-94`, compare over a grid of inputs: base {0.3,0.5,0.8}, footY {−500,0,37.5,900}, grid {(0,0),(3,7),(40,66)}, h {64,304}); `BuildingInRowZeroDrawsAboveItsTiles` (0.8 dynamic prop at y 0 of a 67-row fixture after the 0-z tiles); `CriticFixtureR4` (A dynamic base 0.8 row 0 tall; B dynamic base 0.3 row 20; S static 0.4 overlapping both → order puts B before S before A); `EqualZOverlapWarns` (two static 0.1 sprites overlapping → one warning containing `equal z 0.1`); `OneWarningPerIdPair` (a 3-cell row of 999-overlapping pairs → 1 warning); `PropertyEveryOverlapIsOrderedOrWarned` (100 seeded random fixtures of ≤12 sprites: for each overlapping pair either the `MapOrder` order matches the §3.3 rule or `CheckPairs` names the pair).
- [ ] **Step 2:** build → FAIL.
- [ ] **Step 3: Implement.** `CheckPairs` buckets by covered cells; overlap threshold 1 world unit; skip tile–tile; camera-dependent rule `|zNear(D) - vi| < (360 + halfHeight(D)) / 1000`.
- [ ] **Step 4:** `--gtest_filter='MapLayoutTest.*:DepthOrderTest.*'` PASS; full `ctest` green.
- [ ] **Step 5: Commit** `"Add MapLayout and DepthOrder: the game's placement and z maths, headless"`

---

### Task 5: `MapGrid` additions and `MapPreview::Build` — the scene and its diagnostics

**Files:**
- Modify: `include/MapGrid.hpp`, `src/MapGrid.cpp`, `include/ContentTools.hpp`, `src/ContentTools.cpp` (move `Warp`, `ReadWarps`, `MapNames` into the header; `ReadWarps`/`MapNames` gain a `const std::string& root` overload, the old ones call it with `ResourcePaths::Root()`)
- Create: `include/MapPreview.hpp`, `src/MapPreview.cpp`
- Test: `tests/MapPreviewTest.cpp`; add cases to `tests/MapGridTest.cpp`

**Interfaces:**
- Consumes: Tasks 3–4; `ImageSource` (Task 2) for image sizes.
- Produces:
  ```cpp
  // MapGrid
  MapLayer LoadCsvChecked(const std::string& path, std::vector<CsvProblem>& problems); // CsvProblem{int line, col; std::string text}; bad cell → -1 and a problem
  int CellColumn(const std::string& path, int x, int y);   // 1-based char column of field x on line y+1 (first non-space); 0 if none
  // MapPreview
  struct Diagnostic { std::string file; int line, col; bool error; std::string text; std::string Format(const std::string& cwd) const; };
  struct Marker { enum Kind { WALL, DOOR, OTHER_INVISIBLE, WARP_FROM, WARP_TO, NPC_COND, NPC_HIDDEN, SIGHT, UNKNOWN_ID, SOLID } kind; int x, y; std::string text; };
  struct Scene { std::string map; int w, h; std::vector<Sprite> sprites; std::vector<std::string> spriteImage; // parallel to sprites
                 std::vector<Marker> markers; std::vector<Diagnostic> diagnostics; std::map<int,int> idCounts; };
  namespace MapPreview {
  Scene Build(const std::string& mapName, const MapCatalog& catalog, ImageSource& images,
              const std::vector<ContentTools::Warp>& warps);   // reads <root>/maps/<map>_{ground,props}.csv
  }
  ```
- Diagnostic texts (exact): `unknown id 5620 at NTUT (x 23, y 42) = line 43, field 24`; `not a number: "5a" at NTUT (x 3, y 1) = line 2, field 4`; `layers differ: ground is 10x8, props is 10x7`; `NPC 103: no sprite for texture "Foo" (the game draws Grant)`; image problems from `GameCanDraw`, located at the image file `1:1` and ending `used by props.json prop 562 textures[0]`; warp warnings `warp NTUT (x 7, y 11) -> TechBuilding (x 4, y 9): source cell is not walkable` / `: no door (990) next to it, so it can never trigger` / `: landing cell is not walkable`.

- [ ] **Step 1: Write failing tests.** `MapGridTest`: `CellColumnWithCrlfAndPadding` (`" -1, 562\r\n"` → field 1 col 6); `CellColumnRaggedAndPastRow` (→ 0); `LoadCsvCheckedReportsLineAndCol`. `MapPreviewTest` on a 4×3 fixture root: `SpriteRectsMatchLayout`; `UnknownIdIsAnErrorWithLineAndField` (exact text above, `line 2`, col from `CellColumn`); `BrokenCellsAreReportedAndTheRestDraws` (`5a`, trailing comma, empty last line → errors for `5a` only, other sprites present) *(Review Focus 1)*; `LayerSizeMismatchIsAnErrorAndStillDraws` *(Review Focus 4)*; `VisibleIfGetsAMarker`; `VisibleFalseDrawsNothingButMarks`; `MissingNpcSpriteUsesGrantSizeAndErrors`; `WarpChecks` (three fixture warps, one per warning); `RealMapsBuildWithoutErrors` (every `MapNames()` except `GENERATED_*` → zero error diagnostics; **print the warning counts per map** so the PR can record them).
- [ ] **Step 2:** build → FAIL.
- [ ] **Step 3: Implement.** Static solidity markers come from `StaticSolid` plus item cells; warps whose `from` is this map produce WARP_FROM, whose `to` is this map WARP_TO.
- [ ] **Step 4:** tests PASS; full `ctest` green (existing `ContentToolsTest` unchanged).
- [ ] **Step 5: Decide warp-check severity:** read the printed counts from `RealMapsBuildWithoutErrors`. If no real map has a warp warning that is a false positive, note "warp checks → errors in `CheckAll` (Task 7)"; otherwise "→ `CheckWarnings`". Record the counts and the decision in `docs/superpowers/plans/2026-12-14-map-preview-notes.md`.
- [ ] **Step 6: Commit** `"Add MapPreview::Build: map scenes with line:col diagnostics and warp checks"`

---

### Task 6: Rendering — map image, legend, palette

**Files:**
- Modify: `include/MapPreview.hpp`, `src/MapPreview.cpp`
- Test: `tests/MapRenderTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct RenderOptions { int scale = 1; bool plain = false; bool grade = true; bool grid = true, walls = true, warps = true, legend = true; };
  namespace MapPreview {
  Rgba Render(const Scene& s, const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o);
  Rgba RenderPalette(const MapCatalog& c, ImageSource& images, const ColorGrade& g, const RenderOptions& o, std::string& summary); // summary "32 tiles, 96 props, 38 NPCs, 12 items"
  glm::ivec2 CellToPixel(const Scene& s, const RenderOptions& o, int x, int y);   // top-left of the cell in the image (used by the viewer)
  }
  ```
- World → image: 1 image px = 4 world units at scale 1 (`SCALE`), i.e. 15.975 px per cell; round to nearest. The canvas = map rectangle ∪ every sprite rect, plus a 12-px top/left gutter for coordinates; outside the map is `0xFF303030`. Art is graded (when `o.grade` and `g.mode==NOIR`) **before** overlays; overlays per spec §3.4 (solid tint `0x40FF0000`, wall hatch red, door blue + `D`, other invisible gray hatch + id, unknown id red box + id, `?` / dashed outline / sight strip for NPCs, `>` + `NAME X,Y` for warps, ring for landings). Legend rows under the map: thumbnail fitted to 2 cells, id, label, count. Palette: sections TILES/PROPS/NPCS/ITEMS by id, each box the sprite's extent in cells with grid, anchor cell outlined yellow `0xFFFFD800`, red corner if solid, id and label; last line `FREE IDS: ...`. Palette default scale 2 is set by the command (Task 7), not here.

- [ ] **Step 1: Write failing tests** `MapRenderTest` (fixture root, fake `ImageSource` returning solid-colour images): `CanvasSizeAtScale1And2`; `CanvasGrowsForOverflowingSprite` (a 64×96 prop at (0,0) → canvas taller than the map) *(Review Focus 3)*; `SixteenPropCentrePixel`; `OffsetPropIs8PxHigherAtScale1` (offsetY 32 world → 8 px); `WallCellIsHatchedRed`; `UnknownIdCellHasRed`; `LegendHasOneRowPerDistinctId`; `GradeChangesArtNotOverlays` (graded vs `grade=false`: art pixel differs as `ApplyGrade` says, hatch pixel identical); `PaletteAnchorOutlinePosition`; `PaletteListsEachIdOnce` (real data); `PlainHasNoOverlays`.
- [ ] **Step 2:** build → FAIL. **Step 3:** implement. **Step 4:** PASS; full `ctest` green.
- [ ] **Step 5: Commit** `"Render map previews, legends and the id palette"`

---

### Task 7: Commands — `--map-image`, `--map-palette`, image checks and warnings in `--check`

**Files:**
- Create: `include/CommandLine.hpp`, `src/CommandLine.cpp`
- Modify: `include/ContentTools.hpp`, `src/ContentTools.cpp`, `src/main.cpp`, `.gitignore`
- Test: `tests/CommandLineTest.cpp`, `tests/MapCommandTest.cpp`; add to `tests/ContentToolsTest.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct ParsedArgs { std::string tool; std::vector<std::string> positional; std::map<std::string, std::string> flags; std::string error; };
  struct ToolSpec { std::string tool; int minPositional, maxPositional; std::set<std::string> boolFlags, valueFlags; };
  ParsedArgs ParseCommandLine(const std::vector<std::string>& args, const std::vector<ToolSpec>& specs); // error e.g. "--map-image: --scale needs a number 1..8"
  namespace ContentTools {
  std::string MapTargetName(const std::string& target, const std::vector<std::string>& mapNames); // "" if not a map; strips folders (/ or \), _ground.csv, _props.csv, .png
  int MapImageCommand(const ParsedArgs& a, std::ostream& out);     // exit 0/1/2 per spec §2
  int MapPaletteCommand(const ParsedArgs& a, std::ostream& out);
  std::vector<std::string> CheckImages(const MapCatalog& c, ImageSource& images);  // errors; called by CheckAll()
  std::vector<std::string> CheckWarnings(const MapCatalog& c);   // tall-prop culling warning (+ warp checks if Task 5 decided so)
  }
  ```
- Exact outputs from spec §2: the not-a-map message (two lines, ending `(to build the game, use: cmake --build build -j4)`), `map-image: skipped GENERATED_CAVE (made by MapGenerator when you enter it)`, summary `map-image: NTUT 50x67 -> mapview/NTUT.png (800x1180, 2 errors, 2 warnings, 63 ms)`, palette summary `map-palette: … -> mapview/palette.png (WxH)`, tall-prop warning text from §2, `--check` summary `OK: no problems (1 warning) in <root>`. Defaults: `--out` `mapview/<Map>.png` / `mapview/`; `--scale` 1 (palette 2); palette regenerated when older than the four JSONs or any image they reference (`PngIO::NewestMtime`). `main.cpp`: `RunContentTool` dispatches `--map-image`/`--map-palette` through `ParseCommandLine` before its `argc > 3` check; `Usage()` lists both; `--check` prints warnings prefixed `warning: ` and its exit code depends on errors only.
- `.gitignore`: add `/mapview/` next to `/playtest/`.

- [ ] **Step 1: Write failing tests.** `CommandLineTest`: flags with and without values; missing value; unknown flag; `--scale 0` and `--scale 9` rejected. `MapCommandTest`: `TargetFromWindowsPathWithSpaces` (`C:\Users\me\My Maps\Resources\maps\NTUT_props.csv` → `NTUT`) *(Review Focus 2)*; `TargetFromPngAndGround`; `NonMapTargetExits2WithCmakeHint`; `AllSkipsGenerated` (writes to a temp `--out`, output contains the skip line, one PNG per other map); `ExitCode1OnErrorsButPngWritten` (fixture with unknown id). `ContentToolsTest.WarningsAreReportedButDontFail` (spec §2: fixture with one 16×200 prop → `CheckWarnings` names it, `CheckImages` with a fake source → none, real `CheckAll()` → none). `TheGamesContentHasNoProblems` stays as is.
- [ ] **Step 2:** build → FAIL. **Step 3:** implement. **Step 4:** PASS; full `ctest` green.
- [ ] **Step 5: Verify by hand:** `./build/RPGEngine.exe --map-image NTUT` → summary line, `mapview/NTUT.png` exists; open it and check it looks like the game (read the PNG). `./build/RPGEngine.exe --map-palette`; `./build/RPGEngine.exe --check` → `OK: no problems (1 warning) …`, exit 0. **Record NTUT's run time** in the notes file (spec target ≤ 0.3 s).
- [ ] **Step 6: Commit** `"Add --map-image and --map-palette; --check loads every image and lists warnings"`

---

### Task 8: VS Code wiring, CI, docs

**Files:**
- Create: `.vscode/tasks.json`, `.vscode/extensions.json`
- Modify: `.gitignore`, `.github/workflows/ci.yml`, `docs/CONTENT.md`, `CLAUDE.md`, `README.md`, `docs/DETECTIVE_PLAN.md`

**Interfaces:** consumes the commands from Task 7.

- [ ] **Step 1: `.gitignore`** `.vscode/` → `.vscode/*` + `!.vscode/tasks.json` + `!.vscode/extensions.json` (+ `!.vscode/settings.json` only if Task 9 commits one).
- [ ] **Step 2: `tasks.json`** exactly as spec §6 (tasks `map: preview this map`, `map: preview all maps`, `map: palette`, `content: check`; inline problem matcher with `autoDetect`; not the default build task). `extensions.json`: `mechatroner.rainbow-csv`.
- [ ] **Step 3: Verify:** `git check-ignore -v .vscode/tasks.json` prints nothing (exit 1); `git check-ignore -v .vscode/settings.json` prints the `.vscode/*` rule (unless Task 9 excepts it); `git status` lists `tasks.json`.
- [ ] **Step 4: CI** (Linux job, after the play scripts): `./build/RPGEngine --map-image all --out mapview` and upload `mapview/` as artifact `mapview-linux`.
- [ ] **Step 5: Docs.** `CONTENT.md` "A map" recipe: the task and Ctrl+Alt+M keybinding JSON (spec §1), opening the PNG to the side, the palette, column selection for walls, "never Rainbow CSV Align/Shrink", 0-based x,y vs `line, field`. `CLAUDE.md`: content tools list (`--map-image`, `--map-palette`, `--check` warnings), §3 new classes in one paragraph, §4 table row "See a map → `--map-image` / viewer", §6 roadmap row 4.7 "in progress" and the verified line. `README.md` roadmap row 4.7/4.8. `DETECTIVE_PLAN.md`: phases 4.7 and 4.8 as in spec §11, the owner's idea of dropping the runtime grade later.
- [ ] **Step 6: Manual look (record in notes):** for StartLab and NTUT, a scratch play script with `--no-grade` that warps to 3 cells and `dump`s; then `--map-image MAP --scale 4 --no-grade`. Compare the PNGs at the same spots; expected differences only: player, moved NPCs, water frame, edge pixels.
- [ ] **Step 7: Commit** `"VS Code tasks for map previews; CI renders every map; docs"`

---

### Task 9: The map viewer window — `--map-view`

**Files:**
- Create: `include/MapViewerModel.hpp`, `src/MapViewerModel.cpp`, `include/MapViewer.hpp`, `src/MapViewer.cpp`
- Modify: `src/main.cpp`, `.vscode/tasks.json`, `.vscode/extensions.json`, possibly `.vscode/settings.json` + `.gitignore`, `docs/CONTENT.md`, `CLAUDE.md`
- Test: `tests/MapViewerModelTest.cpp`

**Interfaces:**
- Consumes: `MapCatalog`, `MapPreview::Build/Render/CellToPixel`, `ContentTools::ReadWarps/MapNames`, `PngIO`, `ColorGrade`.
- Produces:
  ```cpp
  class MapViewerModel { public:
      MapViewerModel(std::string resourceRoot, std::string mapviewDir);
      void Open(const std::string& map);
      bool Poll();                         // true if a dependency changed and the picture was rebuilt; keeps the last good Rgba on parse errors
      const Rgba& Picture() const; const Scene& CurrentScene() const; const std::vector<Diagnostic>& Problems() const;
      std::vector<std::string> Dependencies() const;   // the map's 2 CSVs, the 4 JSONs, connections.txt, display.json, every image used
      std::string HoverText(int x, int y) const;       // "x 23, y 42 | ground 4 Concrete.png | prop 562 NTUT BUILDING7, 12x8 cells, solid"; "" outside
      RenderOptions options; std::string statusLine;   // "redrawn 0.12 s after NTUT_props.csv changed"
      // single window
      bool ClaimLock(int pid, const std::function<bool(int)>& processAlive);  // writes viewer.lock; false if a live viewer holds it
      void WriteRequest(const std::string& map) const;                       // viewer.request
      std::string TakeRequest();                                             // reads and deletes; "" if none
  };
  class MapViewer { public: int Run(const std::string& map); };   // GL/ImGui loop; returns exit code
  ```
- `main.cpp`: `--map-view MAP` (MAP as in `MapTargetName`) runs before `App` is created: if `ClaimLock` fails, `WriteRequest(map)`, print `map-view: switched the open viewer to NTUT`, exit 0; else create the PTSD context and `MapViewer::Run`. Window title via `SDL_SetWindowTitle(SDL_GL_GetCurrentWindow(), "Map viewer: NTUT")`.
- Frame loop: `context->Setup()` (ImGui new frame) → every 300 ms `Poll()` and `TakeRequest()` → ImGui: toolbar (map combo from `MapNames`, zoom fit/1–4×, wheel zoom, drag pan, toggles grid/walls/warps/legend/grade), the picture via `ImGui::Image` on one GL texture re-uploaded when `Poll()` is true, hover tooltip from `HoverText` using `CellToPixel` inverse, Problems list (click → centre that cell), status line → `ImGui::Render()` + `ImGui_ImplOpenGL3_RenderDrawData` → `context->Update()`. The viewer reads mouse/keys from ImGui IO (it is a tool, not a game screen; `GameInput` is not involved).
- VS Code: task `map: open viewer` = `cmake -E copy_if_different build/RPGEngine.exe build/viewer/RPGEngine-viewer.exe` (Windows; Linux copies `RPGEngine`) then launch the copy with `--map-view ${file}` and `RPGENGINE_RESOURCE_DIR`, `isBackground: true`. Status-bar button: find a maintained task-button extension on the VS Code Marketplace; if one exists, add it to `extensions.json` and its button config to `.vscode/settings.json` (and except that file in `.gitignore`); if none, document the Ctrl+Alt+M-style keybinding for `map: open viewer` in `CONTENT.md` instead. Record the choice in the notes.

- [ ] **Step 1: Write failing tests** `MapViewerModelTest` (fixture root in a temp dir): `DependenciesOfAFixtureMap` (exact list, sorted); `TouchedJsonMarksChanged` and `TouchedImageMarksChanged` (`fs::last_write_time` bumped → `Poll()` true; untouched → false); `ParseErrorKeepsLastGoodPicture` (write `5a` into the CSV → `Poll()` true, `Picture()` unchanged size and non-empty, `Problems()` has the `not a number` error; fix it → picture rebuilt) *(Review Focus 1)*; `HoverTextForPropNpcItemEmptyAndOutside`; `StaleLockIsIgnored` (lock with pid 999999, `processAlive` false → `ClaimLock` true) *(Review Focus 5)*; `LiveLockRefuses`; `RequestIsConsumedOnce` *(Review Focus 5)*; `OptionsReachRender` (`options.grid=false` → no grid pixel).
- [ ] **Step 2:** build → FAIL. **Step 3:** implement `MapViewerModel`. **Step 4:** PASS; full `ctest` green.
- [ ] **Step 5: Implement `MapViewer` and `--map-view`.** Build; no new warnings.
- [ ] **Step 6: Verify by hand:** `./build/RPGEngine.exe --map-view StartLab` opens; edit and save `StartLab_props.csv` (change one id) → redraw within ~0.3 s; hover shows the id; a second `--map-view NTUT` switches the window and prints the switch line; run the VS Code task and rebuild the game while the viewer is open (link succeeds). Read a screenshot of the window. All play scripts still PASS (`for s in tests/play/*.play; do ./build/RPGEngine.exe --script "$s" --hidden; done`).
- [ ] **Step 7: Docs:** `CONTENT.md` viewer section (button/task, what it shows, rebuilding while open); `CLAUDE.md` §3 one line on `MapViewer`, §6 verified line. Note for the owner's play-test: feel of zoom/pan and the button flow need a person.
- [ ] **Step 8: Commit** `"Add the map viewer window (--map-view) with live redraw and hover info"`

---

## After the last task

- Full verification: build (3 known warnings only), `ctest` all green, `--check` OK, every play script PASSED, `--map-image all` with zero errors.
- Whole-branch review, then ask the owner before pushing and opening the PR (`gh -R MrAAAswat/RPGEngine pr create`, body ending with the Claude Code line).
