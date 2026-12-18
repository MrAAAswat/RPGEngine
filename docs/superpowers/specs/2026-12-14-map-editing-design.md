# Map editing: design (phases 4.7, 4.8 and the phase 8 groundwork)

Status: **approved design, 2026-12-14.** Written by three agents (designer, critic, fixer) over four
review rounds; the critic's final acceptance rating was 92/100. The owner's decisions are in §11 and
the map viewer window they chose is §6b. Facts were checked against the code at c7ad561. §12 maps
every review item to its resolution. Two small points from the last review are folded in: expected
NPC visibility is `visibleIf && visible` (as `NPC.cpp:69-75`), and the parity check uses the existing
`Map::IsNPCApproachActive()` instead of a new `HasApproach()`.

**Approach.** Build only what map editing needs now (`docs/DETECTIVE_PLAN.md` Direction), as engine
pieces with no detective or Pokémon names. New code runs headlessly and takes its inputs explicitly:
the resource root and the layers are parameters, because `ResourcePaths::Root()` is cached once per
process and tests need fixture folders. Errors name the file and the field or cell. This revision
takes the review's advice to simplify rather than add machinery:
- the preview no longer claims pixel-exactness;
- game-view (camera) rendering is gone from the command line;
- the parity guard compares **numbers** (positions, sizes, z, visibility, walkability) instead of
  pixels. That makes it exact, threshold-free and immune to PTSD's unstable tie order.

**What the owner gets first (milestone A, one PR):**
- Run the task **`map: preview this map`** on a map CSV (Ctrl+Alt+M with the suggested keybinding).
  Under a second later, `mapview/<Map>.png` beside it shows the map drawn with the game's placement
  rules, the noir grade, every invisible wall and solid cell over the sprites, the warps, a grid with
  0-based coordinates, and a legend of the ids used.
- Mistakes show up in the Problems panel on the exact CSV field.
- `mapview/palette.png` shows every id with its sprite at true size around the anchor cell you type
  it into.

- **The map viewer window (§6b):** a button in VS Code opens `RPGEngine --map-view <Map>`, a small
  engine window that shows the same picture, redraws when the map or its data is saved, and shows
  the id and what it is under the mouse.

Footprints and Tiled come later or not at all (§10).

---

## 0. Facts this design rests on (checked in code)

| Fact | Where |
| --- | --- |
| Cell centre `(-288 + x·63.9, 288 - y·63.9)`, Y up; tiles `+ yOffset`; props and vehicles `+ offset·SCALE/3`; NPCs `+ visualOffsetY·SCALE/3`; all scale 4 | `src/Map.cpp:345-350, 370-382, 422-449` |
| Items: cell centre, scale 3, z 0.1, texture from `props/` | `src/Map.cpp:186`, `src/Item.cpp:12-16` |
| Defaults: prop `dynamicZ` true (`Map.cpp:148`), NPC `zIndex` 0.5 and `dynamicZ` true (`Map.cpp:264-265`) | as cited |
| PTSD draws each sprite centred on its translation, size = image px × scale, GL_NEAREST | `PTSD/src/Util/TransformUtils.cpp`, `PTSD/src/Core/Texture.cpp:64-65` |
| Dynamic z: props `base - screenY/1000 + cantor·1e-6 + h·2e-5` (`Prop.cpp:63-88`); NPCs/vehicles `base - screenY/1000 + gridY·1e-6 + x-term + h·2e-5` (`Character.cpp:66-94`; `Vehicle : Character`). `screenY` is relative to the camera (`Map::Move`). | as cited |
| **Draw order for equal z is unspecified**: `Renderer::Update` pushes children onto a vector, pops them from the back into a `std::priority_queue` (not stable) | `PTSD/src/Util/Renderer.cpp:38-60` |
| Props and vehicles are culled by **centre** with a 6-cell margin (383.4); tiles with a 2-cell margin; NPCs and items aren't culled. Culled props don't run `Prop::Update`, so their z is stale. | `src/Map.cpp:513-550` |
| Prop 559 `TechBuilding12.png` is 304 px tall → half-height 608 > 383: it pops in at the screen edge | `Resources/data/props.json:215-224` |
| NPC sprites: direction cascade, then the `Grant_*` fallback | `src/NPC.cpp:291-335` |
| Grayscale PNG → `INDEX8` (PTSD rejects it); RGB PNG → `RGB24` with pitch `w*3`, and no `GL_UNPACK_ALIGNMENT` is set, so `w*3 % 4 != 0` draws skewed. No PNG in `Resources/` has either problem today (critic's scan). | `PTSD/lib/sdl2_image/IMG_stb.c:116-125`, `PTSD/src/Core/TextureUtils.cpp:4-20` |
| `IsWalkable` = bounds, ground, prop, item (steps 1-3), active NPCs (4), **vehicles' cells (4b)**, **the player's cell (5)** | `src/Map.cpp:580-630` (4b `:616-620`, 5 `:627-630`) |
| The NTUT car (prop 204, `PROP_CAR_MOVE`) moves every unpaused frame and respawns with a raw `+24` | `src/Vehicle.cpp:20-44` |
| NPC visibility = `Map::Holds(visibleIf)`, i.e. the game's `Rules` + `GameContext` | `src/NPC.cpp:55-57`, `include/Map.hpp:92-95`, `include/Rules.hpp:96-101` |
| `ResourcePaths::Root()` is fixed on first use | `src/ResourcePaths.cpp:119-121` |
| Warps fire when the player bumps into an unwalkable 990 next to their own cell; prop 24 is talk-across | `src/Player.cpp:111-113`, `src/App.cpp:304-305, 342-346` |
| Walls (999) are per placement: the NTUT block in rows 42-45 is shared by 562/563/564/551 and trimmed per spot | `Resources/maps/NTUT_props.csv` |
| `TheGamesContentHasNoProblems` fails on every string `CheckAll()` returns | `tests/ContentToolsTest.cpp:17-19` |
| `SaveSystem` replaces files with one `fs::rename` (no remove first) | `include/SaveSystem.hpp:191` |
| `RunContentTool` rejects `argc > 3` | `src/main.cpp:57` |
| The exe is fully static (only system DLLs) | `PTSD/cmake/Dependencies.cmake:79`, MinGW `-static`, critic's `objdump` |
| `Map` exposes `GetWorldOffsetX/Y()`; `Character` exposes `IsMoving()`, `GetGridX/Y()` | `include/Map.hpp:126-127`, `include/Character.hpp:33` |

---

## 1. Workflow in VS Code (milestone A)

1. One-time setup:
   - Build as today (`cmake --build build -j4`).
   - Trust the folder when VS Code asks (Restricted Mode blocks tasks).
   - Accept the recommended Rainbow CSV extension. Use it for column colours and hover only, never
     its *Align*/*Shrink* commands: they rewrite the right-aligned CRLF file into a huge diff.
   - Optionally add the keybinding from `docs/CONTENT.md` to your user `keybindings.json`:
     `{ "key": "ctrl+alt+m", "command": "workbench.action.tasks.runTask", "args": "map: preview this map" }`.
2. Open `Resources/maps/NTUT_props.csv` (or `_ground.csv`) and run **`map: preview this map`**
   (Ctrl+Alt+M, or *Terminal → Run Task…*). The panel stays silent unless there are problems.
3. Open `mapview/NTUT.png` to the side. VS Code's image preview reloads when the file changes. The
   tool writes `NTUT.png.tmp` and `fs::rename`s it over the PNG in one step, so the preview never
   sees a missing or half-written file.
4. To pick an id, open `mapview/palette.png`. Each entry shows:
   - the sprite at true size around the highlighted **anchor cell** (the CSV field you type the id
     into);
   - its size in cells, solid or walkable, and its label.
5. Type `562`, save, run the task again. Errors appear in **Problems** with a squiggle on the exact
   field (`unknown id 5620 at NTUT (x 23, y 42) = line 43, field 24`); the PNG shows a red box with
   `5620`.
6. Before committing: `RPGEngine --check`, `ctest` and the play scripts, as today.

Coordinates: the PNG axes, `--map-text`, `connections.txt`, NPC patrol points and every message use
**0-based x, y**. Map messages also give `line L, field F` (1-based, as editors and Rainbow CSV's hover
show them).

---

## 2. Commands (exact arguments and output)

These are content tools: they run before any window or GL context exists. `RunContentTool` keeps its
four current tools; the new ones are parsed by `CommandLine` (§5) instead of the `argc > 3` check.

### `--map-image TARGET [--out PATH] [--scale N] [--plain] [--no-grade]`

- **`TARGET`** is one of:
  - a map name (`NTUT`);
  - a path to either layer's CSV (`${file}`; `_ground.csv` and `_props.csv` are stripped);
  - a preview image `<Map>.png` in any folder (so running the task while `mapview/NTUT.png` has
    focus re-renders NTUT; `.png` is stripped and the rest must be a known map name);
  - `all`.

  Anything else exits 2 with:
  ```
  map-image: "src/App.cpp" is not a map; open a Resources/maps/<Name>_ground.csv or _props.csv
  (to build the game, use: cmake --build build -j4)
  ```
- **`--out`**: a file for one map, a folder for `all`. Default `mapview/<Map>.png` / `mapview/`, at
  the repo root and gitignored. It is not under `Resources/`, which `cmake --install` copies whole.
- **`--scale N`**: 1..8, default 1 (16 px per cell). With `--scale 4` one image pixel = one game
  screen pixel, for side-by-side comparison with a play-script dump.
- **`--plain`**: art only, with no grid, overlays or legend.
- **`--no-grade`**: colour art. By default the art goes through `ColorGrade::Gray` and the tint from
  `display.json`, without the vignette (it is screen-space). Overlays are drawn after grading, in
  colour.
- **`all`** skips `GENERATED_*` and says
  `map-image: skipped GENERATED_CAVE (made by MapGenerator when you enter it)`.
- **Palette refresh**: every run also regenerates `mapview/palette.png` when it is older than any of
  `data/{tiles,props,npcs,items}.json` **or any image they reference**. `PngIO` already stats those
  images for its cache, so the palette follows art replacements (`docs/ART.md`).

Output: diagnostics, then one summary line per map (ids and cells in this example are illustrative):
```
Resources/maps/NTUT_props.csv:43:97: error: unknown id 5620 at NTUT (x 23, y 42) = line 43, field 24
Resources/maps/NTUT_props.csv:12:31: warning: warp NTUT (x 7, y 11) -> TechBuilding (x 4, y 9): no door (990) next to it, so it can never trigger
Resources/maps/PokeMart_props.csv:6:13: warning: draw order of NPC 104 (x 4, y 5) and prop 11 (x 4, y 6) depends on where the camera is; the image shows the order seen from NPC 104
Resources/props/foo.png:1:1: error: RGB PNG 198 px wide: rows would be skewed in the game (save it with an alpha channel); used by props.json prop 562 textures[0]
map-image: NTUT 50x67 -> mapview/NTUT.png (800x1180, 2 errors, 2 warnings, 63 ms)
```
- Format: `path:line:col: error|warning: message`. The path is relative to the current folder when
  the file is inside it, otherwise absolute; always with `/`.
- **CSV cell**: line = y+1, col = 1-based character column of the field's first non-space character
  (`MapGrid::CellColumn`).
- **JSON entry**: the line and column of its id, found with the regex `"id"\s*:\s*562(?![0-9.])`, so
  `56` never matches inside `562`; line 1 if not found.
- **Image file**: `1:1`.
- **Exit code**: 0 = no errors (warnings allowed); 1 = errors (the PNG is still written); 2 = usage.

### `--map-palette [--out FILE] [--scale N] [--no-grade]`

Writes `mapview/palette.png` at **scale 2 by default**, so it stays readable when fitted to a pane.
Prints `map-palette: 32 tiles, 96 props, 38 NPCs, 12 items -> mapview/palette.png (2048x6800)` plus
any image diagnostics.

Sections Tiles / Props / NPCs / Items, sorted by id. Each entry is a box the size of the sprite's
extent in cells, with:
- the grid, and the anchor cell outlined in yellow;
- a red corner if the entry is solid;
- the id in large type and the label in small (3×5 font, upper-cased, `?` for other characters);
- for invisible props, their editor look (§3.4).

A last line lists the free id ranges.

### `--check`: errors and warnings kept apart (fixes R2)

- `ContentTools::CheckAll()` stays **errors only**. It gains `CheckImages(const MapCatalog&, ImageSource&)`: every image referenced
  by tiles/props/npcs/items must load and pass `PngIO::GameCanDraw`. Errors look like
  `props.json: prop 562: textures[0] "foo.png": …`. Today's data passes (critic's scan), so
  `TheGamesContentHasNoProblems` stays green and its meaning is unchanged.
- New `ContentTools::CheckWarnings(const MapCatalog&)`: the tall-prop culling warning (`props.json: prop 559
  (TechBuilding12.png): 608 world units from its centre to its edge, more than the 383 the game keeps
  drawn off-screen; it pops in at the screen edge`). Milestone B3 fixes the engine and removes this
  warning.
- `--check` prints errors, then the warnings prefixed `warning: `. The summary becomes
  `OK: no problems (1 warning) in <root>`. **The exit code depends on errors only.**
- **Signatures (fixes N4).** `ContentTools::Check*` read through `ResourcePath(...)`, and
  `ResourcePaths::Root()` is a function-local static fixed on first use (`ResourcePaths.cpp:119-121`).
  So the new checks take what they read as parameters: `CheckImages(const MapCatalog&, ImageSource&)`
  and `CheckWarnings(const MapCatalog&)`. `CheckAll()` and `--check` build the catalog from
  `ResourcePaths::Root()` and call them with `PngIO`.
- New test `ContentToolsTest.WarningsAreReportedButDontFail`. It loads `MapCatalog::Load(fixtureRoot)`
  from a temp folder with one 16×200 prop image (`TestHelpers` writes it with `PngIO::SavePng`) and
  asserts:
  - `CheckWarnings(catalog)` names that prop;
  - `CheckImages(catalog, fakeSource)` returns no errors;
  - `CheckAll()` on the real data still returns nothing.

  It doesn't depend on prop 559, so it keeps testing after B3 removes 559's warning.
- `CLAUDE.md` §3 and §6 are updated in the same PR: "`--check` reports no problems; warnings are
  listed but don't fail".
- The warp checks (§3.5) start as `--map-image` warnings. Step A4 runs them on every real map and
  lists the hits in the PR. With no false positives they move into `CheckAll()` as errors in the same
  PR; otherwise they move into `CheckWarnings()`.

---

## 3. What the preview promises, and how each promise is kept

### 3.1 The promises (honest version)

The map image is **the game's placement and look, drawn without a camera**. The promises:
1. **Placement**: every sprite's centre and size are exactly what the game computes for it (§3.2).
   Kept in A by golden tests that cite the game's lines. Kept in B by the numeric parity check
   against the running game, on every map.
2. **Images**: the same files, frame 0, with the same NPC fallback. An image the game can't draw is an
   error and a magenta box, never a nice-looking picture.
3. **Solidity**: the solid overlay is exactly the game's `IsWalkable` for the static layers. Kept in B
   by comparing the full walkability grid on every map.
4. **Draw order**: for every pair of **overlapping** sprites, either the image uses the order the game
   uses (§3.3 says which), or `--map-image` prints a warning naming the pair. That is a property, and
   it is tested by brute force over all overlapping pairs.
5. **Not promised**: sub-pixel edges (GL rasterises fractional positions from the 63.9 pitch; the
   preview rounds), the vignette, animation beyond frame 0, NPC positions after they walk, vehicle motion and the car's spawn timer (vehicles are drawn at their spawn cell; B1 checks only their size), the order
   of equal-z overlaps (PTSD's is unspecified), and how culling looks while moving (warned, then
   fixed in B3). The manual check in A7 looks at the pixels once.

### 3.2 Parity table

| Game | Preview | Kept by |
| --- | --- | --- |
| Cell, tile, prop, vehicle, NPC, item centres (`Map.cpp:345-382, 422-449`) | `MapLayout::CellCentre/TileCentre/PropCentre/NpcCentre/ItemCentre` | A3 golden tests; B1 numeric parity on every map; B2 makes `Map` call them |
| Size = image px × scale (4; items 3) | `MapLayout::DrawRect` | same (B1 compares the game's real `GetSize()·scale`) |
| Water tile 1 draws `Water1..7`, frame 1 at start (`Map.cpp:323-354`) | `MapCatalog`: the single hard-coded case `TILE_WATER_SOLID → tiles/Water1.png` | A2 test; B2 makes `Map` take the frames from the catalog |
| NPC sprite cascade + `Grant_*` fallback (`NPC.cpp:291-335`) | `MapCatalog::NpcSprite(base, facing, exists)` + an error naming `npcs.json: NPC 103: texture` | A2 cascade tests; B1 compares the sprite size of every NPC on screen; B2 makes `NPC::LoadSprites` call it |
| `visible:false` NPCs draw nothing; textureless props aren't rendered (`Map.cpp:454`) | not drawn; overlay markers only | A4 tests |
| PTSD format table + RGB row alignment | `PngIO::GameCanDraw` | A1 test loops over every `SDL_PIXELFORMAT_*` and asserts it matches `Core::SdlFormatToGlFormat(f) != -1` (PTSD's own function) |
| z formulas (`Prop.cpp:63-88`, `Character.cpp:66-94`) | `DepthOrder::PropZ`, `CharacterZ`, verbatim | A3 test against verbatim pasted copies; B1 compares the live z values; B2 makes `Prop`/`Character` call them |
| `IsWalkable` steps 1-3 (`Map.cpp:580-603`); steps 4, 4b and 5 are NPC, vehicle and player cells (`:605-630`) | `MapCatalog::StaticSolid(ground, prop)` + item cells (the overlay); B1 adds NPCs by `visibleIf`, vehicle cells and the player cell | A3 table test; B1 grid comparison on every map; B2 makes `Map` call it |
| Noir grade (shader) | `ColorGrade::Gray` + tint, on the CPU | existing `ColorGrade` tests (the shader "does the same", per `ColorGrade.hpp`); vignette knowingly left out |

### 3.3 Draw order in the map image (fixes R3, R4)

A map image has no camera, but dynamic z depends on one. The preview uses one **well-defined key per
sprite** and then checks every overlapping pair:

1. **Static z values**: tiles, items, static props. Sort their distinct z values: `v0 < v1 < … < vk`
   (today 0, 0.1, 0.2, 0.3, 0.4).
2. **Each dynamic sprite D** (dynamic props, NPCs, vehicles) gets `zNear(D)`: its z with the camera on
   its own anchor cell, i.e. `screenY` = its offset only (`DepthOrder::PropZ/CharacterZ`). Its band
   is the number of static values `< zNear(D)`.
3. **Key**:
   - static sprite with value `vi`: `(2i, insertion index)`;
   - dynamic sprite in band `b`: `(2b-1, camera-free z)`, where camera-free z is the formula with
     `screenY` = world y. Among dynamic sprites this is the game's order at any camera, because only
     differences matter.

   Sort by key. This is a total, deterministic order. It needs no merge and no graph.
4. **What each pair gets**:
   - **dynamic–static**: decided by `zNear(D)` against `vi`, i.e. the order the game shows when the
     player stands at D;
   - **dynamic–dynamic in the same band**: the game's order;
   - **static–static with different z**: the game's order.
5. **Pair check** (`DepthOrder::CheckPairs`). Sprites are bucketed by the cells their rect covers.
   Pairs whose rects overlap by at least 1 world unit get a warning in three cases (tile–tile pairs
   are skipped, since they overlap by 0.1 only):
   - **equal z** (two static sprites, or a dynamic one whose `zNear` equals a static value):
     `… equal z 0.1: the game may draw either on top`;
   - **camera-dependent**, a dynamic–static pair whose order flips while both are on screen:
     `|zNear(D) - vi| < (360 + halfHeight(D)) / 1000`. The message names both and says which view
     the image shows;
   - **band conflict**, two dynamic sprites in different bands whose band order contradicts their
     camera-free order.

   So promise 4 holds: every overlapping pair is either drawn in the order stated above or named in a
   warning. Warnings are one per pair of ids per map, so a wall of 999s doesn't flood the output.
6. The critic's fixture from R4 is a test:
   - A: dynamic, base 0.8, row 0, tall;
   - B: dynamic, base 0.3, row 20;
   - S: static, z 0.4, overlapping both.

   Expected: B under S, A over S. If A and B overlap: a band-conflict warning, or none if their order
   agrees. A brute-force property test over random fixtures asserts promise 4.

### 3.4 Overlays (all off with `--plain`)

1. **Grid** at the real pitch (15.975 px per cell at scale 1). 1 px lines at 35% black, every 5th
   darker, 0-based numbers every 5 cells along the top and left. The map rectangle has a 1 px border
   and the outside is dark gray. The canvas grows to fit sprites that overflow the map.
2. **Solid cells**: a 25% red tint on every cell `StaticSolid` blocks, plus item cells. Walls against
   art, at a glance.
3. **Invisible props**, by data rule with no new JSON field:
   - textureless + solid → red hatch;
   - `GameConfig::PROP_INVISIBLE_DOOR` (990) → blue with `D`;
   - any other textureless prop → gray hatch with its id (so 24 shows "24").
4. **Warps** (`connections.txt`): `>` in the source cell and `TECHBUILDING 4,9` beside it; a small
   ring on landing cells.
5. **NPCs**:
   - `?` for `visibleIf`;
   - a dashed outline and the id for `visible:false`;
   - a faint strip of `sightRange` cells along `sightDirection`.
6. **Unknown id**: a red box with the id.
7. **Legend** under the map: one row per id used, with a thumbnail fitted to 2 cells, the id, the
   label and the count.

### 3.5 Map diagnostics

| Severity | Check |
| --- | --- |
| error | unknown id in either layer |
| error | a cell that isn't a number (`MapGrid::LoadCsvChecked`, line:col) |
| error | layers not the same rectangle |
| error | NPC sprite missing (the game falls back to Grant) |
| error | image the game can't draw |
| warning | warp source cell not walkable |
| warning | warp source with no adjacent 990 |
| warning | warp landing cell not walkable |
| warning | the draw-order pair warnings (§3.3) |
| warning | tall prop over the culling margin (also in `--check` warnings) |

---

## 4. Large props, invisible walls and footprints

- **Walls stay per placement** (999 cells in the props CSV), as authored today. There is no
  type-level `footprint` field and no footprint tooling. Reasons:
  - the NTUT data shows shared, per-spot trimmed wall blocks;
  - a type footprint would warn about intended gaps;
  - phase 8 gives a better tool (§8).
- **Now** the owner *sees* walls against the sprite: the solid tint and the 999 hatch over the graded
  sprite, and big-prop extents in the palette, which show which cells to wall before placing.
- **Typing walls**: VS Code column selection (Shift+Alt+drag) works because the CSVs are padded into
  aligned columns. `CONTENT.md` gets a short recipe. No `--fill` tool: Tiled's rectangle fill replaces
  it in phase 8, and phase 9's maps are made in Tiled.
- **Doors**: the warp checks catch a warp that can't fire.

---

## 5. Classes and files

| File | Milestone | What it does |
| --- | --- | --- |
| `include/Raster.hpp`, `src/Raster.cpp` | A | `struct Rgba { int w, h; std::vector<uint32_t> px; }`; pure drawing: `Blit` (nearest, scaled, alpha-over), `Fill`, `Tint`, `Hatch`, `Outline`, `DashedOutline`, `Line`, `Ring`, `Text` (built-in 3×5 font: digits, A-Z, `?>.,-:`), `ApplyGrade(const ColorGrade&)`. |
| `include/PngIO.hpp`, `src/PngIO.cpp` | A | The only SDL code (SDL_image, no `SDL_Init`): `LoadPng(path) → {Rgba, originalFormat, problem}` with a path+mtime cache; `GameCanDraw(format, width) → problem` (pure); `SavePng(rgba, path)`, which writes `path.tmp`, then one `fs::rename` (as `SaveSystem.hpp:191`); `NewestMtime(paths)`. |
| `include/MapCatalog.hpp`, `src/MapCatalog.cpp` | A | One headless parse of the visual and solidity fields of `tiles/props/npcs/items.json`: `Load(resourceRoot, errors)`. Each entry holds kind, id, label, image path(s) (texture lists and `{"type":"sequence"}` as in `Map.cpp`), drawScale, world offset, base z, dynamicZ (defaults as `Map.cpp:148, 264-265`), walkable, NPC visible, raw `visibleIf` JSON (parsed by the caller's `Rules`), facing, sight, and the JSON line and column of its id. Also: `NpcSprite(base, facing, exists)` (the cascade and Grant fallback, with `exists` injected) and `StaticSolid(groundId, propId)`. Water is its one hard-coded case. Errors name file and field (`props.json: prop 7: offsetX: must be a number`). |
| `include/MapLayout.hpp`, `src/MapLayout.cpp` | A | Pure placement maths: `CellCentre`, `TileCentre`, `PropCentre`, `NpcCentre`, `ItemCentre`, `DrawRect`, `CULL_MARGIN_PROPS`, `CULL_MARGIN_TILES`. In B: `InView(kind, screenRect)`. |
| `include/DepthOrder.hpp`, `src/DepthOrder.cpp` | A | `PropZ`, `CharacterZ` (verbatim formulas), `MapOrder(sprites)` (§3.3 keys), `CheckPairs(sprites) → warnings`. |
| `include/MapPreview.hpp`, `src/MapPreview.cpp` | A | `Build(MapInput, catalog, warps) → Scene` (sprites with world rect, z data, cell, id, kind; markers; diagnostics; pure data). `Render(scene, ImageSource&, options) → Rgba`, `RenderPalette(catalog, ImageSource&, options) → Rgba`. `ImageSource` is `PngIO` in the tool and an in-memory fake in tests. In B: `ExpectedObjects(scene, worldOffset) → std::vector<DrawnObject>` (§9). |
| `include/CommandLine.hpp`, `src/CommandLine.cpp` | A | Parses `TOOL [positional] [--flag [value]]…` against a per-tool spec; errors like `--map-image: --scale needs a number 1..8`. |
| `MapGrid` (existing) | A | adds `LoadCsvChecked(path, errors)` and `CellColumn(path, x, y)`. |
| `ContentTools` (existing) | A | adds `MapImageCommand`, `MapPaletteCommand` (return the exit code), `CheckImages()` (in `CheckAll`), `CheckWarnings()`; `Warp`, `ReadWarps` and `MapNames` move into the header for reuse. |
| `src/main.cpp` | A | dispatches `--map-image` and `--map-palette`; `Usage()` lists them; `--check` prints warnings. |
| `include/DrawnObject.hpp` | B | `struct DrawnObject { kind, id, spawnCell (identity), cell, centre (world), size (optional), z, visible, moving; }`, plus `CompareObjects(expected, actual) → mismatches`, pure. |
| `Map` (existing) | B | `DescribeObjects() const → std::vector<DrawnObject>`: reads its tiles/props/vehicles/NPCs/items as they are (translation − world offset, `GetSize()`·scale, `GetZIndex()`, visible, moving). Also `HasApproach() const`. Read-only; changes no behaviour. |
| `NPC`, `Vehicle` (existing) | B | read-only `GetSpawnX/Y()` (the fields exist: `NPC.hpp:109`, `Vehicle.hpp:21-22`). |
| `PlaytestHost` / `App` (existing) | B | `CheckMapParity() → std::string error` for the play command `compare_preview` (§9): readiness, NPC `visibleIf` through `m_Rules`/`m_Game`, comparison. |

There are seven new pairs in A (`Raster`, `PngIO`, `MapCatalog`, `MapLayout`, `DepthOrder`,
`MapPreview`, `CommandLine`). The NPC sprite resolver and the solidity rule live in `MapCatalog`
rather than in files of their own.

---

## 6. VS Code files and the Windows exe lock

**Exe lock.** Nothing runs for long: one map takes about 0.1-0.3 s at scale 1 (measured in A6, and
the summary line prints the time). Windows locks `build/RPGEngine.exe` only for that moment. A
`cmake --build` that links at that exact instant fails and is rerun. No task starts on folder open, so
there is no `task.allowAutomaticTasks` prompt. A future watcher would run a copied exe (§10).

**`.gitignore`**
```diff
-.vscode/
+.vscode/*
+!.vscode/tasks.json
+!.vscode/extensions.json
@@ next to /playtest/
+/mapview/
```
PR checks:
- `git check-ignore -v .vscode/tasks.json` prints nothing (exit 1);
- `git check-ignore -v .vscode/settings.json` prints the `.vscode/*` rule;
- `git status` lists `tasks.json`.

**`.vscode/tasks.json`** (committed). The preview is **not** the default build task (fixes R9):
Ctrl+Shift+B keeps whatever the user has for building C++. Each map task carries the same inline
problem matcher, because VS Code can't define named matchers in `tasks.json`:
```jsonc
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "map: preview this map",
      "type": "process",
      "command": "${workspaceFolder}/build/RPGEngine",
      "windows": { "command": "${workspaceFolder}/build/RPGEngine.exe" },
      "args": ["--map-image", "${file}"],
      "options": { "cwd": "${workspaceFolder}",
                   "env": { "RPGENGINE_RESOURCE_DIR": "${workspaceFolder}/Resources" } },
      "presentation": { "reveal": "silent", "revealProblems": "onProblem", "panel": "dedicated",
                        "clear": true, "showReuseMessage": false },
      "problemMatcher": {
        "owner": "rpgengine", "source": "RPGEngine",
        "fileLocation": ["autoDetect", "${workspaceFolder}"],
        "pattern": { "regexp": "^(.+?):(\\d+):(\\d+): (error|warning): (.*)$",
                     "file": 1, "line": 2, "column": 3, "severity": 4, "message": 5 }
      }
    },
    { "label": "map: preview all maps",  "...": "same, args [\"--map-image\", \"all\"]" },
    { "label": "map: palette",           "...": "same, args [\"--map-palette\"]" },
    {
      "label": "content: check",
      "type": "process",
      "command": "${workspaceFolder}/build/RPGEngine",
      "windows": { "command": "${workspaceFolder}/build/RPGEngine.exe" },
      "args": ["--check", "${workspaceFolder}/Resources"],
      "options": { "cwd": "${workspaceFolder}" },
      "presentation": { "reveal": "always", "panel": "dedicated", "clear": true },
      "problemMatcher": []
    }
  ]
}
```
(The `"..."` rows stand for the full copies written in the real file.)
- The lazy `(.+?)` also matches Windows absolute paths. `autoDetect` resolves both relative and
  absolute paths.
- `content: check` has no matcher, because its lines carry no line numbers yet.
- The tasks assume the single-config `build/` the repo uses. `CONTENT.md` says so, and says to build
  first.

**`.vscode/extensions.json`**: `{ "recommendations": ["mechatroner.rainbow-csv"] }`.

**`docs/CONTENT.md`**, recipe "A map", covers:
- the task and the suggested Ctrl+Alt+M keybinding;
- opening the PNG to the side;
- the palette;
- column selection for walls;
- "never Align/Shrink";
- 0-based coordinates vs `line, field`.

---

## 6b. The map viewer window (owner decision 5)

The owner wants the preview to be part of the engine and opened by a button. The PNG command
(§2) stays: tests, CI and agents use it, and the viewer draws with exactly the same code.

**What the person sees.** A button in VS Code's status bar, **Map viewer**, runs the task
`map: open viewer` on the open map CSV (or its `mapview/<Map>.png`). A window titled
`Map viewer: NTUT` opens showing the map as `MapPreview` renders it, with an ImGui toolbar:
- the map (drop-down of every map), zoom (fit, 1×–4×; mouse wheel), pan (drag);
- toggles: grid, walls and solid cells, warps, legend, noir grade (starts as `display.json` says);
- a **Problems** list (the same `error`/`warning` lines the command prints; click one to centre the
  cell);
- hover: the cell `x, y`, the ground tile id and texture, and the props-layer id with its kind
  (prop/NPC/item), label (`comment`, NPC first line or item name), size in cells, solid or walkable;
- a status line: `redrawn 0.12 s after NTUT_props.csv changed`.

It redraws by itself: every 300 ms it compares the modification times of the map's two CSVs,
`tiles.json`, `props.json`, `npcs.json`, `items.json`, `connections.txt`, `display.json` and the
images the map uses, and rebuilds only when one changed. A file caught half-written (parse error)
leaves the last good picture on screen with the error in **Problems**, and the next save fixes it.

**Single window.** The viewer writes `mapview/viewer.lock` (its process id). A second
`--map-view OtherMap` while one is open writes `mapview/viewer.request` with the map name and exits
0; the open viewer polls it, switches map and removes it. A lock whose process is gone is ignored.

**Exe lock.** A window that stays open would keep `build/RPGEngine.exe` locked on Windows. The task
`map: open viewer` first runs `cmake -E copy_if_different build/RPGEngine.exe
build/viewer/RPGEngine-viewer.exe` (the exe is statically linked, so the copy runs) and launches the
copy with `RPGENGINE_RESOURCE_DIR` set; PTSD finds its shaders through its source-tree fallback.
Rebuilding the game while the viewer is open therefore works; the viewer keeps running the old code
until it is reopened. Running `RPGEngine --map-view` directly works too but locks that exe.

**Code.**
- `MapViewerModel` (headless, tested): which files a map depends on and whether any changed; the
  hover text for a cell; the lock and request files; the toolbar state → `MapPreview` options.
- `MapViewer` (thin GL/ImGui, not unit-tested): uploads the `Raster` as one GL texture, draws it with
  `ImGui::Image` in a scrolling child, and turns mouse positions into cells via `MapViewerModel`.
  It runs inside PTSD's normal loop from `main` (`--map-view` replaces `App`), using PTSD's existing
  ImGui setup; the window title and size come from `SDL_GL_GetCurrentWindow()`, so PTSD is not edited.
- No game state, no `GameContext`, no input through `GameInput` beyond quitting: the viewer is a
  tool, not a game screen.

**VS Code.** `.gitignore` also excepts `.vscode/settings.json`, which holds only the status-bar
button for the recommended task-button extension (the builder confirms the extension id and its
setting key; if no suitable extension exists, the fallback is the task plus the Ctrl+Alt+M
keybinding). `extensions.json` recommends it alongside Rainbow CSV.

---

## 7. Build order and tests: milestone A (`phase4.7/map-preview`)

A changes no game behaviour and touches no `Map`, `Prop`, `Character` or `NPC` code. Each step ends
green (`ctest`, no new warnings).

| Step | Build | Tests (headless, in `TEST_FILES`) |
| --- | --- | --- |
| A1 | `Raster`, `PngIO` | `RasterTest`: blits at scales 1/2/3/4 land on the expected pixels; alpha-over; hatch and outline pixels; every glyph is 3×5; `ApplyGrade` = `ColorGrade::Gray`·tint. `PngIOTest`: **round-trip** in a temp dir (proves SDL_image without `SDL_Init` on both CI platforms); after `SavePng` no `.tmp` remains and an existing PNG was replaced. Committed fixtures `tests/fixtures/png/{gray8,rgb5,rgb4,rgba5}.png` (made by a 20-line Python snippet quoted in the test) give "grayscale…", "skewed…", OK, OK. The format table matches `Core::SdlFormatToGlFormat` for every `SDL_PIXELFORMAT_*`. |
| A2 | `MapCatalog` | Real `Resources/`: no errors; 999/990/24 textureless; tile 1 → `Water1.png`; items scale 3 from `props/`. Fixture root: bad field types name file and field; sequence textures expand; id line and column found, and `"id": 56` is not found inside `"id": 562`. `NpcSprite`: every cascade case and the Grant fallback (mirrors `NPC.cpp:305-335`). `StaticSolid` truth table. |
| A3 | `MapLayout`, `DepthOrder` | Golden values citing the game lines: `CellCentre(0,0) = (-288, 288)`; `(10,0).x = -288 + 639`; prop `offsetY 24` → +32 world; NPC `visualOffsetY 24` → +32 **+ 24** (every `Character`, so NPCs and the car, is lifted by 24 in its constructor, `Character.cpp:6`; found by the manual look in Task 8); item rect = 3× image. `PropZ`/`CharacterZ` = **verbatim pasted copies** of `Prop.cpp:63-88` / `Character.cpp:66-94` over a grid of inputs. `MapOrder`: an 0.8 building in row 0 of a 67-row fixture draws above its tiles; **the R4 fixture** (B under S, A over S); dynamic–dynamic order in a band equals the camera-free order. **Property test**: for random fixtures, every overlapping pair is either in the order §3.3 states or reported by `CheckPairs`. Equal-z overlap → warning. |
| A4 | `MapPreview::Build` + diagnostics; `MapGrid::LoadCsvChecked`, `CellColumn` | Fixture 4×3 map: sprite rects; unknown id → `…_props.csv:2:5: error: unknown id 5620 at T (x 1, y 1) = line 2, field 2`; a non-number cell; `visibleIf` marker; `visible:false` draws nothing; missing NPC sprite → Grant size + error; the three warp checks. `MapGridTest`: `CellColumn` with CRLF, padding, ragged rows, x past the row. **Run the warp checks and pair warnings on all real maps; record the hits and counts in the PR**, and decide where the warp checks go (§2). |
| A5 | `Render`, legend, palette | Pixel probes on the fixture: canvas size at scale 1 and 2; growth for a big prop in row 0; the 16×16 prop's centre pixel; the offset prop 8 px higher at scale 1; hatch colour in a 999 cell; red in the unknown-id cell; legend rows = distinct ids; palette anchor outline position; graded vs `--no-grade` pixels differ as `ApplyGrade` says. |
| A6 | `CommandLine`; `MapImageCommand`, `MapPaletteCommand`; `main`; `CheckImages`, `CheckWarnings`, the `--check` output | `CommandLineTest`: flags, missing values, unknown flags, `--scale 0`. `ContentToolsTest`: path stripping (`…/NTUT_props.csv` → `NTUT`); a non-map target → exit 2 with the cmake hint; `WarningsAreReportedButDontFail`; `TheGamesContentHasNoProblems` unchanged. `MapPreviewDataTest` (real data): every non-generated map builds with no errors; every referenced image passes `GameCanDraw`; the palette lists each id once; palette staleness follows a touched image (temp copy). Record NTUT's run time. |
| A7 | `.vscode/tasks.json`, `extensions.json`, `.gitignore`; Linux CI step `./build/RPGEngine --map-image all --out mapview` + artifact `mapview-linux`; `CONTENT.md` recipe; `CLAUDE.md` (content tools, `--check` warnings, §4 table, §6); `README.md` roadmap; `DETECTIVE_PLAN.md` phase 4.7 | `git check-ignore` checks. **Manual look, recorded in the PR:** for StartLab and NTUT, a play script with `--no-grade` warps to 3 cells and `dump`s; then `--map-image MAP --scale 4 --no-grade`. Read both PNGs at the same spots (expected differences: player, moved NPCs, water frame, edge pixels). **Person's play-test in VS Code:** the task, preview reload, Problems navigation, and whether zoom survives a reload. |
| A8 | `MapViewerModel`, `MapViewer`, `--map-view`; task `map: open viewer`; the status-bar button; `.gitignore` exception for `settings.json` | `MapViewerModelTest`: the dependency list for a fixture map; a touched `props.json` or image marks it changed, an untouched one doesn't; hover text for a prop, an NPC, an item, an empty and an out-of-bounds cell; lock and request files (stale lock ignored, request consumed once); toolbar options reach `MapPreview`. **Play-test by a person:** open from the button, edit and save a CSV, see the redraw; hover; a second map from the button switches the open window; rebuild the game with the viewer open. |

---

## 8. Phase 8: Tiled without padding (`objectalignment: center`)

**Evaluation.** Tile-**layer** tiles in Tiled are drawn bottom-left aligned, with one `tileoffset` per
tileset. To show centred big sprites, every image would need padding to a common margin. With real
data (TechBuilding12 overflows 144 px down; `offsetY: -144`), a 16×16 prop would become a ~160×160
mostly-empty image. Offsets that aren't multiples of 3 (`68`, `20`, `16`, … on 20+ props) can't be
padded to whole pixels at all. **Padding is rejected.**

Tile **objects** in an object layer, in a tileset with `objectalignment: "center"` (Tiled ≥ 1.4), are
drawn centred on the object's position. That is PTSD's rule. **Adopted**; images are used as they are.

1. **`--tiled-tileset`** (generated from `MapCatalog`, like the schemas from `Rules`) writes
   `Resources/tiled/`:
   - `ground.tsj` (tile images, ids = tile ids);
   - `props.tsj` (image collection, tile id = engine prop id, `objectalignment: "center"`, images
     referenced in place);
   - `markers.tsj` (generated 16×16 editor looks for 999/990/24, committed);
   - `npcs.tsj` (Down sprites, centre-aligned, string id as a tile property).

   `ContentToolsTest` fails if they're out of date.
2. **Layers**:
   - `ground` (tile);
   - `props` (tile; only props ≤16×16 with zero offset);
   - `markers` (tile; 999/990/24, painted per placement with the rectangle tool);
   - `objects` (object layer, `draworder: topdown`): big or offset props and NPCs as centre-aligned
     tile objects (NPCs never in a tile layer, by string id), warps (rectangles with
     `target_map/x/y`), trigger zones.

   Topdown sorts by centre y, the quantity the game's dynamic z uses.
3. **Markers keep their ids (fixes R8).** `MapSource` returns `ground`, `props` and `markers` as id
   layers, not a boolean mask. The engine's props grid gets the marker id where the props layer is
   empty, so `GetPropType` still returns 990 (doors, `Player.cpp:111-113`) and 24 (talk across,
   `App.cpp:304-305`), and `IsWalkable` is unchanged. A cell with both a prop and a marker: if the
   marker is 999 and the prop is solid, the prop wins (same behaviour). A 999 under a **walkable**
   prop (a crosswalk 202/203, a flower) is a load error naming map, layer and cell, because the
   props layer would win and the wall would be lost silently (`NTUT.tmj: layer markers (x 5, y 9):
   wall under walkable prop 202 would be lost; remove one`). A 990 or 24 under any prop is the same
   kind of error. The case "a wall under another building's anchor" works because
   solid props block anyway. CSV maps are unchanged (markers already live in the props CSV).
4. **Positions** convert through the cell pitch: `worldX = -288 + (x-8)/16·63.9`,
   `worldY = 288 - (y-8)/16·63.9`, so Tiled's 16 px vs the game's 15.975 px never accumulates. The
   anchor cell (solidity, interaction, z tiebreak) is the cell nearest to `world − dataOffset`. The
   sprite is drawn at the object's exact position (owner decision 3). Snapping: *Snap to Fine Grid*
   with 2 divisions puts centres on cell centres.
5. **Validation** (errors name map and object):
   - a tileset without `objectalignment: "center"`;
   - rotation ≠ 0, flip bits, or width/height ≠ image size;
   - a big or offset prop in the `props` tile layer (`NTUT.tmj: layer props (x 23, y 42): prop 562 is
     198x132; put it in the objects layer`);
   - an NPC in a tile layer;
   - 990/24 under a prop.
6. **Phase 8 tests** include a `.tmj` fixture where the play script **walks into a door** (not the
   `warp` effect), both ways, and talks across a 24. Doors that silently stopped working would fail
   here.
7. **Spike first**: one 3-object map made in Tiled confirms that a centre-aligned object stores its
   centre as `x, y` (Tiled's docs say so; Tiled couldn't be run here).

`--to-tiled MAP` converts a CSV map losslessly: small zero-offset props → `props`; 999/990/24 →
`markers`; the rest → objects at anchor + offset; that map's `connections.txt` lines → warp objects.

---

## 9. Milestone B (`phase4.8/map-parity`): the guard, then the game on the shared code

**B1. Numeric parity check (fixes R1, R3, R5; corrected for N1, N2, N3, N5).** Play-script command
**`compare_preview`** (no arguments). `App::CheckMapParity()` does four things.

1. **Waits until the game is ready (N5).** Readiness needs all of these:
   - state `UPDATE`;
   - the map not paused (`Map::IsPaused()`);
   - the player not moving;
   - no NPC approach active (new read-only `Map::HasApproach()`, true when `m_ApproachNPC` locks);
   - at least **2 overworld frames since the last level load** with the player still. The first
     frame runs `Prop::Update`, which computes dynamic z; the second removes the one-frame lag after
     the camera moved.

   The command waits up to 120 frames. If it is still not ready, it stops the script with
   `compare_preview: not ready after 120 frames: dialogue open` (or `map paused`, `player moving`,
   `NPC approaching`). It never compares stale z. A `MapEntered` trigger that opens a dialogue means
   the script needs a `press` first; the message says so.
2. **Reads the live objects.** `Map::DescribeObjects()` returns, for each object:
   - kind and id;
   - **identity = kind + spawn cell** (tiles, props and items: their cell; NPCs and vehicles: their
     spawn point, via new read-only getters `NPC::GetSpawnX/Y()` and `Vehicle::GetSpawnX/Y()`);
   - current cell;
   - centre (translation − world offset);
   - size (`GetSize()`·scale; none when there is no drawable);
   - z;
   - visible;
   - whether it is moving (NPCs and vehicles).

   Together with the getters and `HasApproach()`, this is all B1 adds to game code. None of it
   changes behaviour.
3. **Computes the expected objects** with `ExpectedObjects(scene, worldOffset, npcVisible)`, the only
   place where camera maths lives (screen position, `InView`, screen-relative z).
   - **NPC visibility (N3)** is computed independently of the NPC objects. `MapCatalog` keeps each
     NPC's raw `visibleIf` JSON. `App::CheckMapParity` parses it with the game's
     `m_Rules.ParseConditions(...)` and evaluates it with `m_Rules.Holds(conditions, m_Game)`. These
     are the same `Rules` and `GameContext` `Map::Holds` uses (`NPC.cpp:55-57`), but the NPC's own
     `IsActive()` is never read, so the comparison isn't circular. `npcVisible` is passed in as a
     callback `int id → bool`, which keeps `MapPreview` free of `GameContext`.
   - An NPC with `visible: false` is expected to have **no drawable**.
4. **Compares** objects matched by **identity** (N2: an NPC or vehicle that left its spawn cell is
   still the same object, not one missing and one extra):
   - **size**: exact, for every object including moving ones;
   - **centre**: within 0.01 world units. Tiles, props and items are compared whether visible or
     not. NPCs that aren't moving are compared at `NpcCentre` of their *current* cell; steps are
     exactly `EFFECTIVE_TILE_SIZE` (`Character.cpp:104-110`), so a walked NPC still sits on the
     grid. Moving NPCs are listed as skipped.
   - **vehicles (N2)**: the NTUT car (prop 204) moves every unpaused frame and resets to its spawn
     with a raw `+24` (`Vehicle.cpp:31-44`), so its centre, z and visible are **not compared**.
     Vehicles are listed as `skipped (vehicle)`; only their size is checked;
   - **visible**: equal for tiles, props, items (culling) and NPCs (`visibleIf`);
   - **z**: within 1e-6, for visible, non-moving objects. Comparing z values makes PTSD's unstable
     tie order irrelevant. The 1e-6 holds right after a warp (few `Map::Move` calls; float error
     about 1e-7). The check is **not** meant for scripts that have walked far, where accumulated
     `translation += dx` error approaches 1e-6. `map_parity.play` only warps;
   - **walkability (N1)**: the game's `IsWalkable(x, y)` for every cell, against the expected
     **`StaticSolid` + item cells + active-NPC cells (by the `visibleIf` result above) + every
     vehicle's current cell + the player's cell**. Those are steps 1-5 of `Map::IsWalkable`
     (`Map.cpp:580-630`), including step 4b (vehicles, `:616-620`) and step 5 (player, `:627-630`).
     The vehicle and player cells come from the game, since they are dynamic state, not placement;
     the static steps 1-3, which B2 replaces with `StaticSolid`, are compared independently.

   Any mismatch fails the command with up to 20 lines such as
   `prop 89 (spawn x 4, y 2): centre y 352.0, preview 341.3`. The report also lists what was
   skipped.

Script `tests/play/map_parity.play`: `warp` to **every non-generated map** in turn and run
`compare_preview` (one camera per map covers all placements and the whole walkability grid). On NTUT
it also runs at 3 cells chosen so that TechBuilding12 sits just inside and just outside the old cull
margin. `PlaytestTest` covers command parsing, the not-ready wait and abort, and reporting (mismatches and skipped objects) with the fake host. `DrawnObjectTest` covers `CompareObjects`: identity matching by spawn cell, the vehicle skip, tolerances, and the walkability grid with player and vehicle cells.

What B1 now catches, and the examples from the reviews:
- `SCALE/3` applied twice to NPCs: centre off by 10.7 → fail;
- the filing cabinet 10.7 px low → fail;
- a wrong NPC sprite or fallback → size mismatch;
- `IsWalkable` drift → grid mismatch;
- culling changes → `visible` mismatch.

What it doesn't check is rasterisation, which A1/A5 cover with unit tests and A7 by eye (§3.1).

**B1 must pass on today's untouched game code before B2 starts.** That proves the preview against
the real engine, not against itself.

**B2. Game on the shared code:**
- `Map::SpawnTilesAndProps` uses `MapLayout`;
- `Map`'s registries come from `MapCatalog` (paths → images; water frames from the catalog);
- `Prop::Update`/`Character::Update` call `DepthOrder`;
- `NPC::LoadSprites` calls `MapCatalog::NpcSprite`;
- `Map::IsWalkable` calls `StaticSolid`;
- culling calls `MapLayout::InView`.

Tests: all play scripts including `map_parity`, and all unit tests. After B2 the game and the preview
share the functions. A bug *inside* a shared function is caught by A3's golden and verbatim tests; a
bug in *how `Map` calls it* (the doubled `SCALE/3`) is caught by B1. Also fix the stale
`GameConfig.hpp:12` comment.

**B3. Bug fix:** cull props and vehicles by **sprite rect**, not centre (`Map.cpp:531-550`);
`InView` takes the rect. TechBuilding12 no longer pops in; `CheckWarnings()` drops the tall-prop
warning. `map_parity`'s NTUT cells test it through `visible`.

---

## 10. Later, and deliberately not built

| Item | When | Reason |
| --- | --- | --- |
| `--watch` for the PNG (polling) | Superseded by the viewer window (§6b) | If built: it runs a copy (`cmake -E copy_if_different build/RPGEngine.exe build/mapview-bin/…`; the exe is static), a lock file `mapview/.watch.lock` keeps a second instance out, it re-renders only maps that use a changed id, at scale 1, with background begin/end patterns in the matcher. |
| Tiled tilesets, `.tmj`, `markers`, `--to-tiled` | Phase 8 | §8. |
| PTSD texture upload fix (`GL_UNPACK_ALIGNMENT 1`, convert other formats) | Stabilise, if the owner allows a PTSD edit | A PTSD change; `CheckImages` keeps bad art out meanwhile. |
| Camera-independent dynamic z (map y instead of screen y) | Phase 8, or earlier if A4's camera-dependent warnings show real problems | A visible gameplay change that needs a play-test. Once done, the preview's pair warnings mostly vanish. |
| `editor` look field + props schema / unknown-key check | When a second invisible prop kind needs its own look | Unvalidated `props.json` keys would be skipped silently. |
| `--flags a,b` to evaluate `visibleIf` (with a `GameContext&`) | Phase 9, if needed | `?` markers suffice for now. |
| Per-type footprint as a Tiled collision-shape hint (never solidity) | Owner decision 4 | Walls are per placement. |
| `--fill`, `--format-map` | Not planned | Column selection now; Tiled rectangle fill later; "no Align" prevents damage. |
| Animated tiles in data (water → `tiles.json`) | When a second animated tile appears | New behaviour, not a move. |
| `palette.md`, `catalog.json`, HTML viewer, VS Code extension | Rejected | The PNG palette shows anchor and extent; the per-map legend maps PNG → id; Tiled is the viewer from phase 8. |
| Source-pixel offset migration | Rejected | Not a preview concern; phase 8 makes offsets defaults. |
| `items.json` `zIndex` (parsed into `ItemProperties`, never used by `Item`) | Small cleanup PR | Remove it from the data, or have `Item` use it; the preview follows `Item.cpp` (0.1). |

---

## 11. The owner's decisions (2026-12-14)

1. **Plan:** phases **4.7 map preview** (milestone A, with the viewer window) and **4.8 map parity**
   (milestone B) come before phase 5, one branch and PR each, recorded in `DETECTIVE_PLAN.md`.
2. **Grade:** the preview follows `display.json` (graded today); `--no-grade` and the viewer's
   toggle turn it off. The owner is considering dropping the runtime grade later and drawing the art
   in the noir style instead; the preview then follows `display.json` with no change.
3. **Phase 8 positions:** exact. A sprite is drawn from its centre where it is placed, as the game
   draws it today; the `props.json` offset is the default position.
4. **Footprints in Tiled:** not now.
5. **How the preview opens:** a button, and part of the engine: the viewer window of §6b, built on
   the headless preview.

---

## 12. Review items and their resolutions

### Round 3 (`6_review_r3.md`)

| Item | Resolution |
| --- | --- |
| N1 walkability grid misses player and vehicles | Confirmed (`Map.cpp:616-620`, `:627-630`). The expected grid is now `StaticSolid` + items + active NPCs (by `visibleIf`) + vehicles' current cells + the player's cell, i.e. all of steps 1-5. No game code is changed before the gate (§9 B1.4). |
| N2 the NTUT car moves | Confirmed (`Vehicle.cpp:20-44`). Vehicles' centre, z and visible aren't compared (listed as skipped); size still is. Objects are matched by kind + spawn cell, with read-only `GetSpawnX/Y()` getters (§9 B1.2, B1.4). |
| N3 where NPC `visible` comes from | `MapCatalog` keeps raw `visibleIf`; `App::CheckMapParity` parses it with `m_Rules.ParseConditions` and evaluates it with `m_Rules.Holds(…, m_Game)`, never reading `IsActive()`; passed to `ExpectedObjects` as an `id → bool` callback (§9 B1.3). |
| N4 the warning test can't reach a fixture | `CheckWarnings(const MapCatalog&)` and `CheckImages(const MapCatalog&, ImageSource&)`; the test loads a fixture catalog with its own tall prop, independent of 559 (§2). |
| N5 readiness | `compare_preview` waits (≤120 frames) for `UPDATE`, not paused, player still, no approach, and 2 frames since load; otherwise it stops with the reason. Z tolerance limited to warp-only scripts (§9 B1.1, B1.4). |
| N6 999 under a walkable prop (phase 8) | Load error naming map, layer and cell (§8.3). |
| N7 task run with the PNG focused | `<Map>.png` accepted as a target (§2). |
| N8 contradictory sample line | Replaced with a dynamic–static pair (NPC vs static desk prop 11, z 0.4); examples marked illustrative (§2). |

### Round 2 (`4_review_r2.md`)

| Item | Resolution |
| --- | --- |
| R1 `compare_preview` can't fail on the doubled `SCALE/3` | Replaced the pixel comparison with a **numeric** object comparison (centre ±0.01, exact size, visible, z ±1e-6), NPCs compared at their current cell (not masked), and a full `IsWalkable` grid comparison, on every map (§9 B1). Both examples now fail. |
| R2 warnings in `--check` break `TheGamesContentHasNoProblems` | `CheckAll()` stays errors-only; new `CheckWarnings()`; exit code on errors only; new test; CLAUDE.md wording updated in the same PR (§2). |
| R3 tie order isn't insertion order | Confirmed (`Renderer.cpp:38-60`, unstable heap). "Exact" removed everywhere. Ties are "unspecified" in the promises; overlapping ties are warnings; B1 compares z values, so ties can't make it flaky (§3.1, §3.3, §9). |
| R4 map-mode merge ill-defined | Replaced by one total key per sprite (static z bands; dynamic sprites placed by `zNear`; camera-free order within a band) plus `CheckPairs`, which warns on every overlapping pair whose order isn't guaranteed. The R4 fixture and a property test are in A3 (§3.3). |
| R5 `--camera` in A | Removed from the CLI. Camera computations exist only inside B1's `ExpectedObjects`. A's manual look uses `--scale 4` (§2, §7, §9). |
| R6 factual slips | Plain `fs::rename` as `SaveSystem.hpp:191`; citations fixed (`Map.cpp:148`, `264-265`, `186`); id search is a whole-number regex, with a test (§0, §2, §7 A2). |
| R7 stale and unreadable palette | Freshness compares against referenced images too, with a test; palette scale 2 by default (§2). |
| R8 collision layer loses 990/24 | Phase 8 `markers` layer keeps ids and feeds `GetPropType`; a conflict rule; phase 8 tests walk into a door and talk across a 24 (§8.3, §8.6). |
| R9 Ctrl+Shift+B taken over | Not the default build task; a named task plus a suggested Ctrl+Alt+M keybinding; the "not a map" exit message names `cmake --build build -j4` (§1, §2, §6; owner decision 5). |
| Verify: TechBuilding12 trips the warning | Yes: prop 559, 304 px → 608 > 383.4 (`props.json:215-224`). Hence `CheckWarnings`, and the B3 fix. |
| Verify: PTSD tie order | Confirmed unstable (see R3). |

### Round 1 (`2_critique.md`), still resolved

| Item | Resolution |
| --- | --- |
| B1 exe lock | Short on-demand runs, no auto-start; a deferred watcher would run a copy (§6, §10). |
| B2 footprints | Dropped; walls per placement, made visible; phase 8 `markers` layer (§4, §8). |
| M1 `.gitignore` | `.vscode/*` + exceptions, verified with `git check-ignore` (§6). |
| M2 formats | `GameCanDraw`, tested against PTSD's function; in `--check` (§2, §3.2). |
| M3 divergences | Fallback, grade, sightDirection, GENERATED skip, tall props, two z formulas, ties: §3. |
| M4 refactor guard | B1 passes on untouched code before B2; water to data deferred (§9). |
| M5 scope | A = 7 small classes plus tasks; the rest deferred or rejected (§5, §10). |
| M6 phase 8 | Centre-aligned objects, NPCs by string id in the object layer, no padding (§8). |
| M7 doors | Three warp checks (§3.5). |
| M8 VS Code wiring | No auto-run, `autoDetect`, explicit resource dir, argument parser, atomic writes (§6). |
| Minors 1-10 | 0-based plus `line, field`; `CellColumn` + "no Align"; column selection; no new JSON fields; no Markdown palette; scale 1 maps / scale 2 palette; init proven by test; 3×5 font kept (TTF unreadable at 5 px); offset migration out; defaults cited correctly. |
