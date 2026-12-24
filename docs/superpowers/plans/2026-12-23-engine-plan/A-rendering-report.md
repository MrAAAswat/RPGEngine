# Analyst A: runtime and rendering. How far PTSD's SDL2/OpenGL can go

Labels: **[V]** I checked it by running something (command and numbers in §2 or in `analysis\A\`). **[R]** I read it in the code (file:line). **[I]** Inferred from code and measurements, not proven. Branch `editor/move-and-npcs`, Debug build `build/` (MinGW g++ 15.2, `-g`, no optimisation).

**Short version.** At today's content size the game is not slow. The largest real map (NTUT) takes **10.1 ms a frame** in Debug on an Intel Iris Xe: median of 3 interleaved 1,800-frame runs, range 9.4-10.6; 8.9 ms (8.8-9.3) without the colour grade [V]. The costs scale badly, though:
- every object on the map is sorted every frame, even when it isn't drawn: about 1.25 µs per object (range 1.20-1.31), so a 200x200 map takes 50.7 ms a frame (49.8-52.5) [V];
- each drawn sprite makes 13 GL calls, about 8-13 µs in Debug (pairs range 5-16) [V/R];
- leaving a map is O(n²): 17 s for a 40,000-tile map, at most about 145 ms of NTUT's 218 ms load/unload round trip [V/I];
- every prop and every NPC animation frame gets its own GL texture: NTUT has 491 prop images but only 51 distinct files [V].

The fixes are mostly small and kept apart from each other: 4 PTSD hot-path fixes, one-pass unloading, shared images, NPC culling, a deterministic animation clock. After them comes an engine-side batched map renderer with an atlas, a camera and a static ground mesh. That batched renderer is what makes "beyond the limit" cheap: big maps, crowds, lights, particles and a resizable window. It needs nothing past GL 4.1 core.

---

## 1. Current state

### 1.1 What one frame does
- **[R] Normal runs:** `main.cpp:231-263` runs `App::Update`, then `ColorGradePass::Apply` (`main.cpp:254`), then `Core::Context::Update`. That call does the swap, `glClear`, and an `SDL_Delay` cap at `FPS_CAP` 60 (`Context.cpp:122-133`, `config.hpp:23`). **Scripted runs** call `NextFrameAtOnce` instead (`main.cpp:175-180`): no wait, swap interval 0 (`main.cpp:230`). Vsync is never set for normal play, so the driver default applies.
- **[R] One renderer for everything.** `App::Update` runs `m_Map->Update()` and then `m_Renderer->Update()` (`App.cpp:68-71`). Map objects and every UI widget are children of that one `Util::Renderer` (`Map.cpp:629-631`, `StartMenu.cpp:21`, `UiWidgets.cpp:36`). UI z is about 90 (`StartMenu.cpp:18-40`); map z is 0 to about 2 (`tiles.json` 0/0.1, props up to 0.85, NPCs up to 1.8).
- **[R] What `Renderer::Update` does** (`PTSD/src/Util/Renderer.cpp:26-63`):
  - it pushes **every** child into a `std::priority_queue` ordered by z (`:42-55`), visible or not;
  - visibility is only tested later, inside `GameObject::Draw` (`GameObject.cpp:8`);
  - `GameObject::Draw` builds three glm matrices for every draw (`GameObject.cpp:12-15`, `TransformUtils.cpp:15-29`), including a view-projection made from the compile-time 1280x720.
- **[R] Depth test and blending are both on** (`Context.cpp:77-79`); the ortho near/far is -100..100 (`TransformUtils.cpp:12-16`). Fragments with alpha below 0.01 are discarded (`Base.frag:12-13`). With the default `GL_LESS`, when two sprites have equal z and overlap, **the one drawn first wins**. `priority_queue` is not stable, so the order among equal-z sprites is the heap's order. Yet the preview's `DepthOrder` documents ties as "the order it was added in" (`DepthOrder.hpp:22`).

### 1.2 The GL calls behind each sprite (Q2)
[R] `Image::Draw` makes 13 GL calls per sprite:
- `UniformBuffer::SetData`: `glBindBuffer` + `glBufferSubData` + `glBindBufferBase` (`UniformBuffer.inl:41-46`);
- `Texture::Bind`: **`glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS)`** + `glActiveTexture` + `glBindTexture` (`PTSD/src/Core/Texture.cpp:28-38`; the query isn't in the brief);
- `glUseProgram`;
- `glGetUniformLocation("u_UVRect")` + `glUniform4f` (`Image.cpp:66-67`);
- `glValidateProgram` + `glGetProgramiv` (`Image.cpp:70` → `Program.cpp:50-54`);
- `glBindVertexArray` + `glDrawElements` (`VertexArray.cpp:55-57`).

`Text::Draw` is the same (`Text.cpp:49-59`).

Ranking for a Release build [I]: debug-build CPU costs shrink there, so per-call driver cost is what's left. The order below follows the callgrind table (Release, llvmpipe) and the drivers' known behaviour.

| # | Cost | Why |
|---|---|---|
| 1 | `glValidateProgram` + status query, every draw | Validates against the current state each time; the status query can force a driver sync. |
| 2 | `glBufferSubData` into a shared UBO | All tiles of one type share one `Image` (`Map.cpp:64,295`) and so one UBO. It is rewritten up to ~300 times a frame while earlier draws still read it, so the driver must copy it or stall. |
| 3 | `GL_DEBUG_OUTPUT_SYNCHRONOUS`, on in every build | `Context.cpp:72-73`. Makes the driver deliver messages on the calling thread, which rules out driver-side threading. No GL messages were logged in round 1's 63 runs [V: 2,317 info / 3,885 warning / 0 error log lines]. |
| 4 | `glGetUniformLocation` | A string lookup per draw. |
| 5 | `glGetIntegerv` in `Texture::Bind` | Cheap, but it is a query on every draw. |
| 6 | One texture bind per draw | Unavoidable without an atlas: every Image has its own texture (§1.3). |
| 7 | The queue of all objects | The only cost that grows with **map area** rather than with what's on screen. Measured at ~1.25 µs per object in Debug (§2). |

### 1.3 Memory and loading (Q3)
- **[R] Every `Util::Image` has its own GL texture and its own UBO,** although the SDL surface is cached (`Image.cpp:39-46`).
- **Who shares images:**
  - only tiles and items share Images, through `ResourceManager::GetImageStore()` (`Map.cpp:64`, `Item.cpp:8`);
  - `Prop` makes a new Image per path per instance (`Prop.cpp:21-25`);
  - `Util::Animation` makes one Image per frame path (`Animation.cpp:13-15`), and each NPC builds four Animations (`NPC.cpp:316-322`);
  - the walk cycle is `{f0, f2, f0, f3}` (`NPC.cpp:299`), so **f0 is loaded twice**: 16 Images for 12 files per NPC.
- **[R] Per-NPC loading:**
  - `BuildWalkCycle` opens up to 12 files with `std::ifstream` per NPC to test they exist (`NPC.cpp:281-301`);
  - missing directions log a warning on **every** load (3,885 warning lines across my runs [V]).
- **[R] Water:** its `Animation` (7 textures) is rebuilt on every `LoadLevel` whenever the *catalog* has the water tile, whether or not the map has water (`Map.cpp:264-271`).
- **[V] Counts per map** (`count.py`, which applies the rules in `Map.cpp:261-399` to the CSVs):

| Map | Size (CSV) | Renderer objects | Tiles | Props drawn / walls (no image) | NPCs | Images (one texture and one UBO each) | Drawn at landing cell |
|---|---|---|---|---|---|---|---|
| StartLab | 13x13 | 163 | 156 | 2 / 1 | 5 | 1 tile + 20 NPC + 2 prop | 98 |
| level | 56x37 | 2,317 | 2,072 | 230 / 443 | 15 | 5 + 189 + 438 | 256 |
| NTUT | 50x67 | 3,702 | 3,300 | 391 / 369 | 11 | 14 + 104 + 491 (**51 distinct prop files**) | 506 |

  Add 7 water Images per load. So NTUT holds **about 616 map textures and as many UBOs**, plus the UI's.
- **[R/V] Leaving a map is quadratic.**
  - `Map::ClearMap` calls `Renderer::RemoveChild` once per object (`Map.cpp:636-642`), and each call is an erase-remove over the whole child vector (`Renderer.cpp:15-18`).
  - Measured: BIG100 (10,000 tiles) takes 0.96 s per round trip (0.94-1.21) and BIG200 (40,000 tiles) 17.1 s (16.6-17.3): about 14-18x the time for 4x the objects [V].
  - Scaled to NTUT's 3,702 objects that is **at most** about 145 ms of NTUT's measured 218 ms round trip [I]. It's an upper bound: scaling the whole BIG100 round trip also scales its linear load part.

### 1.4 Culling (Q4)
- **[R] Tiles and props are culled; NPCs and items are not.**
  - Tiles are culled with a 2-tile margin (`Map.cpp:436-451`), props and vehicles with 6 tiles (`Map.cpp:453-474`).
  - NPCs and items are never culled. `NPC::Update` sets visibility at `NPC.cpp:80, 85, 118, 121` from `IsActive() && m_IsVisibleFromConfig`.
  - Items are hidden only when collected (`Item.cpp:19-23`); looted items are never spawned (`Map.cpp:382-384`).
  - NPC updates are skipped while paused (`Map.cpp:478-481`).
- **[R/V] The margins draw far more than the screen shows.** About 375 tiles are drawn at NTUT's landing cell, against ~273 on screen. Props are drawn 6 tiles out.
  - Walls and doors (props without an image) are never drawn but are still iterated and culled every frame (`Map.cpp:376, 458-465`): 369 of them on NTUT.
  - The margins are written twice, in `Map.cpp:438,454` and in `MapLayout.hpp:26-27`. That comment cites stale lines `Map.cpp:516, 532`.
- **[R] What culling must keep:**
  - `"visible": false` NPCs never load sprites (`NPC.cpp:306-308`);
  - `visibleIf` and `looks` are evaluated every frame per NPC (`NPC.cpp:72-73`);
  - line of sight and movement must keep running off-screen (`NPC.cpp:99-114`).

### 1.5 Camera and depth (Q6)
- **[R] There is no camera.** `Map::Move` adds the delta to every tile, prop, NPC, vehicle and item (`Map.cpp:484-492`); `WarpTo` moves everything once (`Map.cpp:494-500`).
- **Dynamic z is screen-relative.** `PropZ` and `CharacterZ` take the sprite's on-screen `translation.y` (`Prop.cpp:66`, `Character.cpp:69`, `DepthOrder.hpp:5-7, 31-34`).
- **`Map::Placed` takes the camera out again:** `cx = at.x - m_WorldOffsetX`; its z is NaN off-screen; footY/worldX are screen-relative (`Map.cpp:552-559`). `MapParity` recomputes z from those (`MapParity.cpp:28-29, 60`). `CameraView` repeats `WarpTo`'s player-centred maths (`MapPreview.hpp:138`).
- **[R] Positions aren't whole pixels.** `EFFECTIVE_TILE_SIZE` is 63.9 while sprites are 64 px (`GameConfig.hpp:11-13`; the comment "48.0f" on `:12` is stale). Adjacent tiles overlap by 0.1 px, so pixel output depends on the order of the float maths. That matters for golden frames.

### 1.6 Frame pacing (Q7)
- **[R] Water** assumes 16.666 ms per frame (`Map.cpp:426-427`).
- **[R/I] `Util::Animation` runs on wall-clock time,** not the script's frame time. It reads `Util::Time` directly (`Animation.cpp:49, 62`) and advances inside `Draw()` (`Animation.cpp:27-30`). In scripted runs `Util::Time` is real time (`main.cpp:179`), while `GameInput::DeltaMs` is the fixed 1/60 s (`GameInput.cpp:22`). So **walk-cycle frames in scripted runs depend on the machine's speed**.
  - A stopped *character* resets to frame 0 (`Character.cpp:27-32`).
  - **Correction to my round-1 "idle dumps are safe": not everything that moves on screen is a stopped character.** NTUT has the moving car: prop 204 = `GameConfig::PROP_CAR_MOVE` (`GameConfig.hpp:34`), placed once in `NTUT_props.csv`.
    - It is a `Vehicle` that keeps driving even while the player stands still (`Vehicle.cpp:19-66`).
    - It is drawn by a `Util::Animation` (`Vehicle.cpp:73`), so it runs on the wall-clock path.
  - Today that animation has a **single frame** (`frames = { m_TexturePath }`, `Vehicle.cpp:72`), so the car's pixels don't vary yet [R].
  - Its position is deterministic, because `Vehicle::Update` uses `GameInput::DeltaMs` (`Vehicle.cpp:20`).
  - The car becomes clock-dependent the moment it gets a multi-frame sprite.
  - The player's walk and run animations are also `Util::Animation`s (`Player.cpp:79-87`).
  - So the accurate statement is: dumps are deterministic only while no multi-frame `Util::Animation` is playing. A5 covers `Vehicle` and `Player` as well as NPCs.
- **[R] Real runs** stack the driver's vsync (if any) on top of `SDL_Delay` pacing (`Context.cpp:127-132`); their delta is variable.

### 1.7 Window (Q8)
- **[R] The window is a fixed 1280x720, set at compile time** (`config.hpp:13-14`, created at `Context.cpp:44-46` without `SDL_WINDOW_RESIZABLE` or `ALLOW_HIGHDPI`).
- **Code that assumes 1280x720:**
  - the view-projection (`TransformUtils.cpp:17-19`);
  - the map's `HALF_W/HALF_H` (`Map.cpp:26-27`);
  - screenshots, which read the back buffer at `GetWindowWidth()` (`AppPlaytest.cpp:85-90`).
- **`ColorGradePass` already follows a size change:** it reallocates its texture when the size changes and copies the back buffer with `glCopyTexSubImage2D` (`ColorGradePass.cpp:119-128`).

### 1.8 Facts not in the brief, and corrections
1. **NTUT is 50x67 and level is 56x37,** not 50x66 / 56x36 [V: `--map-image` prints "NTUT 50x67"]. The last CSV line has no newline, so `wc -l` undercounts.
2. **Leaving a map is O(n²)** (§1.3) [V].
3. **`glGetIntegerv` runs on every draw** in `Texture::Bind` (`Texture.cpp:29-30`) [R].
4. **Walk animations in scripted runs run on wall-clock time** (§1.6) [R/I].
5. **f0 is loaded twice per direction;** 1000 NPCs add **5.2 s (5.1-5.7)** to a map load in Debug [V].
6. **Water textures are rebuilt on every load** [R].
7. **Equal-z ties:** the game uses heap order, the preview insertion order (§1.1) [R].
8. **`items.json` `zIndex` is ignored:** `Item.cpp:16` and `MapCatalog.cpp:260` both hard-code 0.1 [R].
9. **CLAUDE.md:152 lists only the path and shader edits as local PTSD changes.** Yet `Image.cpp`'s `u_UVRect`/`SetSrcRect` ("NEW CODE", `:64-68, :124-134`), `Texture.cpp`'s `GL_NEAREST`/clamp (`:59-69`) and `Animation.cpp`'s "FIX 1/FIX 2" (`:68-89`) are local changes too [R; inferred from their comments].
10. **PTSD forwards SDL events to ImGui only while `WantCaptureMouse`** (`PTSD/src/Util/Input.cpp:96-100`). This matters for any interactive in-game panel [R].
11. **This laptop has an RTX 3050, but the game runs on the Iris Xe** (log "Renderer: Intel(R) Iris(R) Xe Graphics"; `Win32_VideoController` lists both) [V].
12. **409 tests pass on this branch** (CLAUDE.md says 400) [V: `ctest`, 48.4 s].
13. **DETECTIVE_PLAN:64-66 lists camera culling as deferred,** but tiles, props and vehicles are already culled [R].

---

## 2. Measurements

**Environment [V].**
- i5-11300H, Intel Iris Xe, "Version: 4.1.0 - Build 31.0.101.5333" (core 4.1 context), Windows 11, Debug MinGW build.
- **Noise is large.** Two other analysts used the machine at the same time.
  - At 300-600 frames, the three runs of one scene differ by up to ±30%: NTUT without grade at 600 frames gave 12.7-17.0 ms; level without grade gave 3.9-5.6 ms.
  - At 1,800 frames, interleaved, the spread falls to about ±5-10%: NTUT 9.4-10.6 ms.
  - So only the 1,800-frame interleaved pairs are used for small differences such as the cost of the grade.

**Method.**
- `timeit.sh` runs `RPGEngine.exe --script X --hidden --out runs/<label>_N` three times from `analysis\A\` and records wall time (`times.txt`; summary in `summary.txt`).
- **Per-frame cost.** Base and idle scripts are identical except `wait 1` vs `wait N`, and both make two dumps, so startup, loading and PNG writing cancel out.
  - For each run n: (idle_n − base_n) / (frame difference).
  - The table gives the median of the three, with min-max beside it (`summarize2.py` → `summary2.txt`; raw times in `times.txt` and `times2.txt`).
  - Round 1 used median(idle) − median(base). These per-run pairs change some medians (e.g. NTUT 600-frame grade 13.88 → 11.39). The ranges are the honest figure.
- **Round 2: interleaved runs** (`interleave.sh`, `interleave2.sh`). Base/idle × grade/no-grade (NTUT), and shown/hidden (1,000 NPCs), alternate within each repetition, so each pair shares the same background load.
- NTUT scripts dismiss the Chief's line-of-sight dialogue first, and every dump checks `expect state OVERWORLD`. I found it in the first try: the brief's script ended in `DIALOGUE`.
- The stress maps come from `mkstress.py` (in `res_stress/`, a copy of `Resources/`, used via `RPGENGINE_RESOURCE_DIR`):
  - copies of NPC 141 (Security1, full walk cycle, no rules) on random free walkable cells of NTUT (seed 1; 2,482 free cells);
  - a WANDER variant (NPC 103);
  - 1,000 × NPC 107 (same sprite, `visibleIf: not_flag roadblock_cleared`), run once shown and once hidden by setting the flag;
  - plain BIG100/BIG200 floor maps.

All figures: Debug build, ms per frame, median (min-max) of 3 runs. Rows marked **interleaved** come from round 2.

| Scene | Frames | Grade on | Grade off |
|---|---|---|---|
| StartLab | 1,800 | 1.14 (1.12-1.21) | 1.09 (0.99-1.13) |
| StartLab | 600 | 2.93 (1.70-3.34) | 2.29 (1.05-2.61) |
| level | 1,800 | 5.90 (5.36-6.19) | not run |
| level | 600 | 6.31 (5.36-8.46) | 5.59 (3.89-5.62) |
| **NTUT, interleaved** | 1,800 | **10.07 (9.35-10.58)** | **8.94 (8.81-9.30)** |
| NTUT, round 1 | 1,800 | 10.14 (9.50-11.73) | not run |
| NTUT | 600 | 11.39 (10.63-13.88) | 13.19 (12.74-17.02) |

| Stress scene (grade on) | Frames | ms/frame |
|---|---|---|
| NTUT copy in res_stress | 300 | 9.73 (9.32-10.25) |
| The same without its 11 NPCs | 300 | 10.46 (9.72-11.30) |
| NTUT + 100 standing NPCs | 300 | 10.94 (10.21-11.22) |
| NTUT + 500 standing NPCs | 300 | 17.03 (15.36-18.56) |
| NTUT + 500 wandering NPCs | 300 | 17.67 (17.10-18.18) |
| NTUT + 1,000 standing NPCs | 300 | 21.65 (18.05-22.52) |
| 1,000 NPCs shown | 300 | 23.14 (21.42-25.12) |
| The same 1,000 hidden by `visibleIf` | 300 | 15.30 (11.16-17.94) |
| **1,000 NPCs shown, interleaved** | 1,800 | **23.26 (21.56-28.93)** |
| **The same 1,000 hidden, interleaved** | 1,800 | **10.16 (9.66-12.84)** |
| BIG100: 10,000 tiles, 375 drawn | 300 | 13.31 (13.09-13.94) |
| BIG200: 40,000 tiles, 375 drawn | 300 | 50.70 (49.84-52.48) |

| Load (Debug), median (min-max) of per-run pairs | Result |
|---|---|
| NTUT ↔ StartLab warp round trip (20 round trips, minus a StartLab-only loop) | **218 ms (212-225)** |
| level ↔ StartLab round trip | 118 ms (116-133); round 1 reported 128 from medians |
| BIG100 / BIG200 round trip | 0.96 s (0.94-1.21) / **17.1 s (16.6-17.3)** |
| Extra map-load time for 1,000 NPCs | **5.2 s (5.1-5.7)** |
| `--map-image NTUT` (CPU raster, B's latency question) | 0.56-0.57 s process (3 runs); the tool reports 349 ms; StartLab 0.24-0.26 s |

**Where the time goes [I, from these differences]:**

| Cost | Measured as | Debug cost |
|---|---|---|
| Per renderer object (queue and visit, culled or not) | (BIG200 − BIG100) / 30,000 | **1.25 µs**. Extreme range (min BIG200 − max BIG100 up to max − min): **1.20-1.31 µs** |
| Per drawn sprite (1,000 NPCs, shown − hidden) | 300 frames: per-run pairs 5.2 / 14.0 / 6.1 µs, median of medians 7.8 µs. 1,800 frames, interleaved: pairs 16.1 / 13.6 / 11.4 µs, median 13.1 µs | **8-13 µs, pairs range 5-16 µs.** This includes the logic a shown NPC runs and a hidden one skips (`NPC.cpp:85-140` against the early return at `:79-82`), so a plain tile draw is likely at the low end. |
| Per hidden NPC (rules each frame, plus queueing) | hidden map − NTUT copy | **not resolved:** 0.5-6 µs depending on the session; the baselines come from different sessions. The lower bound is the 1.25 µs queue cost. |
| Grade pass (fixed full-screen copy and draw) | NTUT interleaved pairs 1.29 / 1.13 / 0.54 ms (median 1.13). StartLab 1,800-frame pairs (not interleaved) 0.05 / −0.01 / 0.22 ms | **0-1.3 ms; can't be resolved more finely here.** The pass doesn't depend on the map, so the NTUT/StartLab gap is contention (NTUT frames keep the GPU busier) or noise. |

**Consistency check on NTUT** (10.07 ms with the grade, interleaved):
- 3,702 objects × 1.25 µs ≈ 4.6 ms (≈45%);
- the cull and update loops over 3,300 tiles and 760 props ≈ 1-2 ms;
- fixed costs (swap, clear, UI, grade) ≈ 1-2 ms;
- that leaves about 2.5-3.5 ms for 506 draws, about 5-7 µs each (≈30%). That is the low end of the NPC-derived range, as expected for plain tiles and props.

NPC behaviour itself is negligible: 500 standing NPCs cost 17.03 ms (15.36-18.56) and 500 wandering NPCs 17.67 ms (17.10-18.18), which overlap.

**What Debug distorts.**
- `-O0` inflates the C++ per-object work (`shared_ptr` copies in `StackInfo`, heap operations, three glm `mat4` multiplications per draw) roughly 5-20x [I].
- The GL driver is Release code either way. So in Release the queue shrinks and the **per-draw GL calls take a larger share.**

**How this squares with the callgrind table** (improvements brief task 4: Release, llvmpipe, `Renderer::Update` 93-97%):
- Both say `Renderer::Update` dominates, because it contains both the queue and every `Draw()`.
- Under llvmpipe each `Draw()` also pays for software rasterisation and validation on the CPU, which pushes the share to 93-97%.
- On the Iris Xe, in Debug, the rest of `App::Update` is about 10-20%.
- Their 458 draws on NTUT against my 506 is a different standing cell or counting; their 1,000-NPC test map shows the same "+1 draw per NPC" I see.

**Caveats.**
- Wall-clock only: no GPU profiler is installed.
- Spread: up to ±30% at short runs and about ±5-10% at 1,800 interleaved frames (see Environment). Figures below about 1 ms (the grade) can't be resolved.
- GL call counts come from code paths (§1.2), because intercepting them would need a proxy DLL in `build/`.
- One run of 147 ended with exit 139 after "PASSED" (the known audio shutdown crash).
- Timings are relative only.

---

## 3. Options and trade-offs

**Culling NPCs and items.**
- (a) Map clears visibility after `npc->Update`: tiny change, but two writers of `m_Visible` and fragile ordering.
- (b) **One `ApplyVisibility()` in NPC** = `active && fromConfig && inView`, with `inView` set by Map beforehand; items use `!collected && inView`. Small, engine-only, keeps every rule.
- (c) Culling inside the renderer from bounds: one place for every kind, but only possible once the map has its own draw list.
- **Chosen: (b) now, (c) inside the batcher later.** (a) lost on fragility.

**Per-draw overhead.**
- (a) Patch PTSD's hot path (validate once, cache the uniform location, query once, opt-in debug output, skip invisible objects before sorting).
- (b) Leave PTSD alone and bypass it only with batching.
- **Chosen: (a) first.** It's about 20 PTSD lines, it helps the UI too (which stays on PTSD), and it gives the before/after numbers batching needs.

**Batching technique** (GL 4.1 core: no DSA, no `glBufferStorage`, no SSBOs, no compute, no multi-draw-indirect).
- (a) **Instanced quads:** per instance a `mat4` model, a `vec4` uvRect and a page (attributes with divisor 1, GL 3.3). The buffer is orphaned each frame with `glBufferData(nullptr)` + `glBufferSubData`.
- (b) A dynamic VBO of 4 vertices per sprite, transformed on the CPU: no instancing, but CPU vertex maths and 4x the upload.
- **Chosen: (a).** It keeps today's exact maths: the same model matrix and the same `uv = vertUv*rect.zw + rect.xy` as `Base.vert:22`. That gives the best chance of identical pixels.

**Atlas or texture array.**
- **Texture arrays** need equal layer sizes. The sprites range from 16x16 tiles to 336x420 (`NTUT_Screen (3).png`), so padding would waste most of the memory.
- **A 2D atlas** packed by shelves at load time from the cached SDL surfaces fits easily [V]:
  - The detective game's sprite folders (`tiles`, `props`, `npcs`, `items`, `player`) hold **392 PNGs, 1.11 Mpx**.
  - All three games' sprite folders together hold **552 PNGs, 1.19 Mpx**.
  - How I counted: `os.walk`, files de-duplicated by normalised path, size from the PNG header.
  - **Correction:** my round-1 figure (784 / 2.21 Mpx) counted every file twice. It globbed `*.png` and `*.PNG` separately on a case-insensitive filesystem.
  - So one 2048² page (4.19 Mpx) is about 27% full before padding, with ample room for 1-px extruded padding.
- **Chosen: the 2D atlas;** a second page if packing fails.

**Static ground.**
- (a) **One instance buffer per map,** built at load, drawn in one call with the camera's view matrix. Water picks its rect from a small uniform array indexed by an instance attribute.
- (b) Chunks of 32x32 with culling: only worth it past about 256x256 or on llvmpipe.
- **Chosen: (a)** (map chunking stays deferred).

**Camera.**
- (a) A view matrix in PTSD's `TransformUtils`: a PTSD change, and the UI must not be moved by it.
- (b) **The camera lives in the engine's batch renderer:** the map is drawn by the engine with `VP × translate(−camera)`, and the UI stays on PTSD in screen space.
- **Chosen: (b),** because it needs no PTSD change. It must keep:
  - `PropZ`/`CharacterZ` fed with `translation − camera` (so z is unchanged);
  - `Map::Placed` subtracting the camera instead of `m_WorldOffset` (the same value);
  - `WarpTo` setting camera = `CellCentre(player)` (the same maths as `CameraView`).

**Frame pacing.**
- (a) Keep the variable delta and fix the two clocks.
- (b) **A fixed 60 Hz simulation with an accumulator in real runs,** vsync on (swap interval 1, falling back to adaptive −1, then to the `SDL_Delay` cap). Scripted runs stay exactly one step per frame.
- **Chosen: (b).** Real runs then behave exactly like scripts, which helps B's play-from-here. Fixed timestep is on the deferred list, so this is an **owner decision**.

**Window and resolution.**
- (a) Draw at the window's size: the UI layout and the HALF_W logic would all have to follow it.
- (b) **A virtual screen:** draw into a 1280x720 FBO, grade from that FBO's texture (which removes the `glCopyTexSubImage2D`), then present with integer scaling and letterboxing. Screenshots read the graded 1280x720 FBO, so dumps are the same at any window size. `SDL_SetWindowResizable`, `SDL_SetWindowFullscreen(DESKTOP)` and the DPI-awareness hint (set before `Context` is created) all come from `main`, with no PTSD change.
- **Chosen: (b).**

**The editor's map canvas** (B sets the budget).
- (a) **Redraw only the changed rectangle on the CPU:** `MapPreview::RenderRect` redraws the sprites that touch the changed cells' rectangle, in `DepthOrder::MapOrder`, and `MapViewer::UploadRect` sends it with `glTexSubImage2D`. Cost grows with the size of the edit; it remains the one renderer for preview, `--map-image` and tests.
- (b) **A GPU canvas** using A6's `SpriteBatch`, fed from `Scene` sprites (`MapCatalog`/`MapLayout`/`DepthOrder` as the single source). Always live, but markers and diagnostics would have to be redrawn with ImGui.
- **Chosen: (a) first; (b) only if B's measured budget is still missed.**

---

## 4. Recommended design

1. **PTSD keeps drawing the UI** (Images/Text, z about 90), with the hot-path fixes applied (`a2_ptsd_prototype.patch`).
2. **The engine draws the map through `SpriteBatch`:** one shader embedded as a string, like `ColorGradePass`, so packaging doesn't change. It works from a `MapDrawList` that is rebuilt each frame.
   - **Static ground:** one instance buffer per map, drawn first.
     - Under `GL_LESS` this decides every equal-z tile-vs-sprite tie in the tile's favour.
     - Today such ties go by heap order: 20 tile types have z 0.1 (Gravel, Road, GreyBrick, HouseFloor and others), items are hard-coded to z 0.1 (`Item.cpp:16`, `MapCatalog.cpp:260`), and props 76, 202 and 203 have a fixed z of 0.1.
     - No real map has such an item or prop on a z-0.1 tile today [V: scan of every `_props.csv`; the only placed item, 255 on FirstRoute 18,4, is on a z-0 tile].
     - So A6 gives items their `items.json` `zIndex` (0.5), read by `MapCatalog`, the single source. That is a deliberate, tested change, and `DepthOrder::CheckPairs` already warns about equal z.
   - **Dynamic sprites** (props, NPCs, items, vehicles, player): culled against `Camera` plus `ViewCull` margins, stable-sorted by z (ties in insertion order, as `DepthOrder` assumes), and drawn in runs per atlas page.
   - **Depth test and alpha discard stay** exactly as they are, so opaque results don't depend on submission order and blending follows the sorted order (GL guarantees blend order within a draw).
   - **Placement and depth still come only from** `MapCatalog`, `MapLayout` and `DepthOrder`; `check_map all` still guards them.
3. **Animations live in the engine** (`SpriteAnimation`, frames from the shared store). They advance in `Update` by `GameInput::DeltaMs`, never in `Draw`.
4. **Each frame:** run the fixed-step simulation (scripts: 1 step) → map batch and UI into the 1280x720 FBO → grade into a second 1280x720 FBO → present scaled to the window → play-script `EndFrame` (reads the graded FBO; the missing-texture check reads the ungraded one) → `DevOverlay` (ImGui, window resolution) → swap. Nothing drawn after `EndFrame` can appear in dumps.
5. **`RenderStats`** counts objects, drawn sprites, draw calls, texture binds and frame times. They are shown by the overlay, written as a `PERF` line in `report.txt`, and put into `Snapshot()` as `render.*`, so play scripts can `expect` draw counts (these are deterministic in scripted runs).

**What this makes cheap ("beyond SDL2's limit"):** lights (a quarter-resolution additive light buffer drawn by the batcher, multiplied in the grade shader); particles (rain, smoke) seeded from `GameContext::Random()`; parallax, camera shake and zoom through the view matrix; film grain seeded by frame number; an optional `NvOptimusEnablement`/`AmdPowerXpressRequestHighPerformance` export so laptops use the discrete GPU.

**Expected scale after A1-A7 [I, to be confirmed by each step's numbers]:**
- per frame, the CPU work grows with on-screen dynamic sprites plus NPC logic (about 6 µs per NPC in Debug, roughly 10x less in Release);
- 256x256 maps (65k ground instances, about 262k vertices) and 1,000-2,000 NPCs at 60 fps on Iris Xe-class GPUs in Release;
- on CI's llvmpipe, fill-limited (about 3 layers at 1280x720 plus the grade) but far faster than 450-1,400 separately validated draws, which also shortens CI's play-script time.

---

## 5. Steps

Each step is one branch and one PR with tests, a CLAUDE.md update and a play-test run of all scripts. Every step must keep `ctest` (409 tests), all `tests/play/*.play` and `check_map all` passing with no new warnings.

**Shared verification used below:**
- **Dumps identical, local (the gate for every step).**
  1. Before the change, on the base commit's build:
     `for s in tests/play/*.play; do ./build/RPGEngine --script "$s" --hidden --out playtest/ab-base/$(basename "$s" .play); done`
  2. After rebuilding, the same loop with `--out playtest/ab-new/...`.
  3. Then `./build/RPGEngine --compare-dumps playtest/ab-base playtest/ab-new --max-pixels 0`.

  No old exe has to be kept: only its dumps are, and `playtest/` is already git-ignored. `--compare-dumps` (A1):
  - pairs `<script>/<name>.png` by relative path;
  - lists missing or extra dumps;
  - prints differing pixels and a bounding box per dump;
  - exits 1 if any dump has more than `--max-pixels` differing pixels.
- **Dumps on CI (informational, owned by A1).** CI already uploads `playtest/` as the `playtest-linux` artifact on every run. A1 adds a step to `.github/workflows/ci.yml` after the play scripts, pull requests only:
  `gh run download -R MrAAAswat/RPGEngine -n playtest-linux --dir base-playtest $(gh run list -R MrAAAswat/RPGEngine -b main -w ci.yml -s success -L 1 --json databaseId -q '.[0].databaseId')`, then
  `./build/RPGEngine --compare-dumps base-playtest playtest --max-pixels 0 >> $GITHUB_STEP_SUMMARY`.
  - `continue-on-error: true`, with `GH_TOKEN: ${{ github.token }}` and `actions: read` permission.
  - It shows llvmpipe differences against the latest green `main`, but doesn't gate, because intended visual changes exist. The local comparison is the gate.
- **Stress maps** are re-created by `tools/perf/mkstress.py` (a copy of `analysis\A\mkstress.py`; not built, like the other `tools/`).

**A1: Measure (S-M, 2 days, no PTSD; includes the informational CI dump step).**
- Files and classes:
  - `engine/include/RenderStats.hpp/.cpp` (pure): `struct FrameCounters {size_t objects, drawn;}` (map objects; counted in the engine by `Map::DrawnCounts()`; today each drawn map object is exactly one draw call) and `class FrameTimes {void Add(float ms); float Percentile(float p) const;}` (a ring of 600).
  - `drawCalls`, which also includes UI draws, is added in A2 from the PTSD `Renderer` counter. A1 needs no PTSD change.
  - `engine/include/ImageDiff.hpp/.cpp` (pure): `ImageDiffResult Compare(const Rgba&, const Rgba&)`, which returns differing pixels, max delta and a bounding box.
  - `Map::DrawnCounts()`: tiles, props, NPCs and items that are visible and have a drawable.
  - `AppPlaytest.cpp` `Snapshot()` adds `"render": {...}`.
  - `main.cpp`: `--perf` adds `PERF frames=N mean=… p50=… p95=…` to `report.txt`.
  - `ContentTools`: `--compare-dumps A B [--max-pixels N]`, using `PngIO`.
  - The informational CI dump step described above.
  - All new files go in `engine/files.cmake`.
- Tests:
  - `tests/RenderStatsTest.cpp`: `FrameTimes.PercentileOfKnownSeries`, `FrameTimes.WrapsAtCapacity`;
  - `tests/ImageDiffTest.cpp`: `ImageDiff.IdenticalIsZero`, `ImageDiff.OnePixelBoundingBox`, `ImageDiff.SizeMismatchIsAnError`;
  - `ContentToolsTest.CompareDumpsReportsDifferences`;
  - `PlaytestTest.RenderPathInSnapshot`;
  - play script `tests/play/render_counts.play`: flag `event_enterNTUT`, `warp NTUT 14 52`, `expect render.npcs M`, `expect render.tiles N`. M is NTUT's active NPCs (11 placed, minus the Chief hidden by `event_enterNTUT`); N is about 375 from the static count. The exact values are fixed on first run and must match `count.py`.
- Verification: `--perf` on the three scenes reproduces §2 within its ranges (NTUT, interleaved, 9.4-10.6 ms with the grade) and every dump is identical. **Mergeable alone.**

**A2: PTSD hot path (S, 1 day, PTSD yes).**
- `Image.cpp:66-70` and `Text.cpp:54-56`: look up the uniform location once, validate once (debug builds only).
- `Texture.cpp:29-30`: query once.
- `Context.cpp:72-73`: debug output only with `PTSD_GL_DEBUG`.
- `Renderer.cpp:26-63`: visible objects only, `std::stable_sort` by z (ties in add order), and a `drawCalls` counter (objects visited and drawn, UI included) that `RenderStats` adds to `FrameCounters`. `PlaytestTest.RenderPathInSnapshot` is extended with `render.drawCalls`.
- `Renderer::RemoveChildren` (one erase-remove pass).
- One-line getters `GameObject::IsVisible/HasDrawable`.
- See `analysis\A\a2_ptsd_prototype.patch`.
- Tests: `tests/RendererTest.cpp`, using a fake `Core::Drawable` that records z, so no GL is needed: `Renderer.DrawsBackToFront`, `Renderer.EqualZKeepsAddOrder`, `Renderer.SkipsInvisibleButVisitsChildren`, `Renderer.RemoveChildrenOnePass`.
- Verification:
  - dumps identical, or each difference traced to an equal-z pair that `DepthOrder::CheckPairs` reports, then explained in the PR;
  - NTUT ms before and after (`--perf`);
  - CI's `first_case.play` duration before and after.
- Docs: CLAUDE.md §3 *Paths* becomes "Local PTSD changes", including the undocumented ones in §1.8 item 9.

**A3: Load and memory (S, 1.5 days, no PTSD).**
- `Map::ClearMap` → `RemoveChildren` (`Map.cpp:636-642`).
- `Prop.cpp:23` → `ResourceManager::GetImageStore().Get(path)` (safe: nothing calls `SetSrcRect`/`SetImage` [R]).
- Water `Animation` built once, only if the map uses the water tile (`Map.cpp:264-271`).
- `NPC::FileExists` results cached (`NPC.cpp:281-284`).
- Missing-direction warnings logged once per texture.
- Tests: `RendererTest.RemoveChildrenOnePass` (from A2), `NpcLifetimeTest` unchanged, play script `tests/play/load_cycle.play` (20 NTUT↔StartLab warps, `expect state OVERWORLD`).
- Verification:
  - round trip 218 ms → **≤70 ms** (Debug, this machine);
  - BIG200 round trip 17 s → **<1 s**;
  - NTUT prop textures 491 → 51 (an A1 log line);
  - dumps identical.

**A4: Cull NPCs and items (S, 1.5 days, no PTSD).**
- `engine/include/ViewCull.hpp/.cpp` (pure): `struct ViewRect {float cx, cy, halfW, halfH;}; bool InView(const ViewRect&, glm::vec2 centre, glm::vec2 size, float margin)`, plus the margin constants moved here from `Map.cpp:438,454` and `MapLayout.hpp:26-27`.
- `NPC::SetInView(bool)` and `NPC::ApplyVisibility()` replace `NPC.cpp:80, 85, 118, 121`. While the map is paused, Map calls `ApplyVisibility()` directly.
- Items: `SetVisible(!IsCollected() && inView)`.
- Tests:
  - `tests/ViewCullTest.cpp`: `ViewCull.InsideMargin`, `ViewCull.EdgeIsExclusive`, `ViewCull.TallSpriteUsesSize`;
  - `NpcLifetimeTest.HiddenByConfigNeverShown`: an invisible NPC with `SetInView(true)` stays hidden;
  - play script `tests/play/culling.play`: on NTUT, `expect render.npcs` = on-screen count; walk 15 tiles; expect it to drop; walk back. `first_case.play` (line of sight, movement) and `map_parity.play` pass.
- Verification uses the same interleaved 1,800-frame method as §2.
  - On the 1,000-NPC map, shown goes from 23.26 ms (21.56-28.93) to **≤13 ms**. The floor is the hidden figure, 10.16 ms (9.66-12.84), plus about 60 on-screen draws and the shown-NPC logic.
  - `render.npcs` drops from 1,000 to about 60.
  - Dumps identical.

**A5: Deterministic animation clock (M, 2 days, no PTSD).**
- `engine/include/SpriteAnimation.hpp/.cpp`:
  - pure `AnimationClock {Advance(float ms); size_t Index() const;}`;
  - a `Core::Drawable` whose frames are shared store Images;
  - replaces `Util::Animation` everywhere the engine uses it:
    - `NPC.cpp:316-346`;
    - `Player.cpp:79-87`;
    - `Vehicle.cpp:73` (the NTUT car, prop 204);
    - `Character`'s `m_Anim*` members.

    After this step `Util::Animation` is used only inside PTSD.
  - `Map.cpp:427` uses `GameInput::DeltaMs()`.
  - `Advance` is called from `Character::Update`, `NPC::Update` and `Vehicle::Update`, and never from `Draw`.
- Tests: `tests/SpriteAnimationTest.cpp`: `AnimationClock.AdvancesByInterval`, `KeepsRemainder` (PTSD FIX 1), `LoopsWithoutLastFrameFlicker` (FIX 2), `PausedDoesNotAdvance`, `SingleFrameNeverChanges`.
- Play script `tests/play/walk_frames.play`:
  - `dump` mid-walk on StartLab (`hold Right 7` then `dump walking`);
  - on NTUT, set the flag `event_enterNTUT`, `warp NTUT 14 52`, `wait_until state OVERWORLD`, then 15 × (`wait 60`, `dump car_N`). That covers one whole 15-s respawn cycle of the car (`Vehicle.cpp:50`), so some dumps show it driving. The frames are fixed by the script, so the run repeats exactly.
  - The script is run twice, and `--compare-dumps run1 run2 --max-pixels 0` must pass after this step. Run it twice before the change too and record the result. Expected: the walking dump differs today; the car dump doesn't, because the car has one frame.
- Verification: the 1,000-NPC load 5.2 s (5.1-5.7) → <0.5 s; NPC textures shared.

**A6: Batched map renderer, atlas, camera (L, 6.5 days, no PTSD).**
- Files and classes:
  - `TextureAtlas` (pure packer `AtlasLayout PackShelves(const std::vector<AtlasImage>&, int pageSize, int padding, std::vector<std::string>& errors)`; an error names the file and its size);
  - `Camera` (pure: `glm::mat4 ViewProjection() const`, the same maths as `TransformUtils.cpp:15-19` with `translate(-centre)`);
  - `MapDrawList` (pure: objects → `BatchSprite{model, uvRect, page, z}`, stable-sorted);
  - `SpriteBatch` (GL: `Begin(const glm::mat4&)`, `Add(const BatchSprite&)`, `End()`).
- Changes elsewhere:
  - Map objects leave `Util::Renderer`; `App` draws the map batch, then the UI renderer.
  - `Map::Move` and `WarpTo` move only the camera.
  - `Prop.cpp:66` and `Character.cpp:69` pass `translation − camera`.
  - `Map::Placed` subtracts the camera.
- Tests:
  - `TextureAtlasTest`: `PackShelves.FitsAllSpritesOfEachGame` (the three games' `Resources/`), `PaddingExtrudesEdges`, `TooLargeImageNamesFile`;
  - `CameraTest`: `Camera.MatchesTransformUtilsAtOrigin`, `CentredOnPlayerMatchesCameraView`;
  - `MapDrawListTest`: `ZMatchesDepthOrder`, `EqualZKeepsSpawnOrder`;
  - `TextureAtlasTest.TexelFetchCoordsMatchNearest`: for u on and next to texel boundaries, the CPU copy of the shader formula picks the same texel as `floor(u*w)`;
  - `MapCatalogTest.ItemZFromItemsJson`: items take `zIndex` from `items.json` (0.5), not the hard-coded 0.1; `MapParityTest` is updated to match.
- Verification:
  - **dumps identical for every frame before the first walk, with one exception: texel-boundary samples (see Risks).**
    - The shader samples with `texelFetch` at local texel coordinates (below), which is meant to reproduce today's choice of texel.
    - Any remaining differences must be bounded: `--compare-dumps playtest/ab-base playtest/ab-new --max-pixels 200` (about 0.02% of a 1280x720 dump). Each differing dump is checked by eye and its count recorded in the PR.
    - Frames after walking are held to the same bound (float rounding from the camera).
  - Shader detail: `ivec2 t = clamp(ivec2(floor(localUv * spriteSize)), ivec2(0), spriteSize - 1); texelFetch(atlas, origin + t, 0)`. That's `floor(u·w)` in the sprite's own texels, as `GL_NEAREST` computes today, instead of a normalised atlas coordinate. The clamp also replaces padding as protection against bleeding;
  - `check_map all` passes;
  - draw calls on NTUT 506 → **≤4**;
  - NTUT Debug 10.1 (9.4-10.6) → **≤4 ms**; 1,000 NPCs → **≤8 ms** (interleaved 1,800-frame medians, with ranges reported).
- Deferred-list item: camera culling becomes real here.

**A7: Static ground, culling in the batch (M, 2.5 days, no PTSD).**
- `MapGroundMesh`: its pure part builds the instance list from `MapGrid` + `MapCatalog` + `MapLayout::Place`; water instances get an animation index.
- Delete the tile loop `Map.cpp:436-451` and the wall entries from the culling loop.
- Tests: `MapGroundMeshTest`: `InstancesMatchPlace`, `WaterInstancesAnimate`, `EmptyCellsSkipped`.
- Verification: BIG200 50.7 → **<5 ms** Debug; dumps identical; `map_parity.play` passes.

**A8: Pacing and window (M-L, 4.5 days, no PTSD).**
- **Split `App::Update` into simulate and draw.** Today one call does both: the state machine, `m_Map->Update()`, then `m_Renderer->Update()` (`App.cpp:39-71`).
  - `void App::Step()`: everything up to and including `m_Map->Update()` (state processing, triggers, NPC and vehicle movement, culling flags).
  - `void App::Draw()`: `m_Renderer->Update()`, and after A6 the map batch first.
  - `Update()` stays as `Step(); Draw();` so nothing else changes. Every state draws; `START` and `END` are handled in `main` as today.
  - `main` real runs: `for (int i = 0; i < pacer.StepsFor(elapsedMs); ++i) app.Step(); app.Draw();`
  - `main` scripted runs: exactly one `Step()` and one `Draw()` per frame, which is byte-for-byte today's order.
  - A state change inside a catch-up step (e.g. a dialogue opening) just makes the remaining steps run in the new state, the same as consecutive frames today.
- **Key presses across catch-up steps.** A new `StepInput : InputSource` (`engine/include/StepInput.hpp`) is installed by `main` for real runs only, wrapping `Util::Input`. Scripted runs keep `Playtest` as the source.
  - `IsKeyDown` ("went down this frame", `GameInput.hpp:12`) is true **only in the first step** of a frame, so one press never opens and closes a menu in two steps.
  - `IsKeyPressed` (held) is true in every step.
  - `DeltaMs()` returns the fixed 16.667 ms.
  - `IfExit` is sticky.
- `FramePacer` (pure: `int StepsFor(double elapsedMs)`, 60 Hz accumulator, at most 5 catch-up steps, extra time dropped).
- `PresentRect` (pure: integer scale plus letterbox).
- `ScreenTarget` (an FBO; `ColorGradePass` grades from it).
- `GameSettings` gets `"display": {"fullscreen", "vsync", "scale"}`: an additive field, so no migration.
- **Resize for testing.** `main` accepts `--window WxH`.
  - It is parsed by a pure `std::optional<glm::ivec2> ParseWindowSize(const std::string&)` in `engine/include/CommandLine.hpp`.
  - `main` calls `SDL_SetWindowSize(SDL_GL_GetCurrentWindow(), w, h)` and `SDL_SetWindowResizable(..., SDL_TRUE)` right after `Core::Context::GetInstance()`, before `--hidden` hides it.
  - It is allowed together with `--script`; `Usage()` lists it.
- Tests:
  - `FramePacerTest`: `AccumulatesFraction`, `ClampsCatchUp`, `ZeroStepsWhenEarly`.
  - `StepInputTest` (with a fake inner `InputSource`): `KeyDownOnlyInFirstStep`, `HeldInEveryStep`, `DeltaIsFixedStep`, `ExitIsSticky`.
  - `PresentRectTest`: `Integer2xAt2560x1440`, `LetterboxAt1920x1080`, `NeverBelow1x`.
  - `CommandLineTest`: `WindowSizeParses` ("1920x1080"), `WindowSizeRejectsMalformed` ("0x720", "1920", "axb").
  - `GameSettingsTest.DisplayDefaultsAndRoundTrip`.
  - Play scripts:
    - every script with dumps identical;
    - `for s in tests/play/*.play; do ./build/RPGEngine --script "$s" --hidden --window 1920x1080 --out playtest/ab-1080/$(basename "$s" .play); done`, then `--compare-dumps playtest/ab-new playtest/ab-1080 --max-pixels 0`. The dumps are still 1280x720 and identical.
- Feel at 60/120/144 Hz needs a person.
- **Owner decision:** fixed timestep.

**A9: Developer overlay (S-M, 2 days, no PTSD; can come any time after A1).**
- `DevOverlay`: an ImGui pane registry; F1 in debug builds or `--overlay`; drawn after `EndFrame`.
- An SDL event watch forwards events to ImGui while `!WantCaptureMouse` (PTSD forwards the other case), and `GameInput` ignores keys while `WantCaptureKeyboard`.
- First pane: Performance (frame-time graph, counters).
- Tests: `DevOverlayTest`: `PanesInRegistrationOrder`, `OffInScriptedRunsUnlessAsked`. Play script `overlay.play` run with `--overlay`: dumps identical to running without it, and the missing-texture check passes.

**A10 (optional, "beyond"): lights and particles (M-L, 5 days, no PTSD).**
- `display.json` `"lighting"` (ambient) and `props.json` `"light": {radius, color, flicker}`, parsed by `MapCatalog` (the single source; errors name the file and field).
- A light FBO, multiplied in `ColorGradePass`.
- A CPU approximation in `MapRender`, so the preview and editor show lights.
- `ParticleSystem` (pure, `RandomService`-seeded).
- Tests: `MapCatalogTest.LightFieldErrorsNameField`, `ParticleSystemTest.SameSeedSamePositions`, `ColorGradeTest.LightingParse`; play script `lights.play` dump.
- Recipe in `docs/CONTENT.md`; `--schema` isn't affected (no new rule kinds).

Total: about 23.5 days for A1-A9 (A1 2, A2 1, A3 1.5, A4 1.5, A5 2, A6 6.5, A7 2.5, A8 4.5, A9 2), plus 5 for A10.

---

## 6. Risks

| Risk | Mitigation |
|---|---|
| **Equal-z tie order** changes pixels (A2, A6) | `--compare-dumps` in every PR. Differences must map to `DepthOrder::CheckPairs` pairs; moving the game to insertion order *matches* the preview's documented rule. Drawing the ground first makes z-0.1 tiles beat items (hard-coded z 0.1) and z-0.1 props; there are none on z-0.1 tiles today [V], and A6 moves items to their `items.json` z (0.5). |
| **Atlas texel boundaries** (A6): positions step by 63.9 px (e.g. 5 × 63.9 = 319.5) and sprites are drawn at 4x, so some fragment centres fall exactly on a texel edge. With normalised atlas UVs, `GL_NEAREST` could round to the neighbouring texel even before any walking. | Sample with `texelFetch` at `clamp(floor(localUv·size))` plus the sprite's atlas origin. That is the same `floor(u·w)` as today, in the sprite's own texel space, so neighbours can't bleed in. Remaining driver rounding differences are bounded by `--compare-dumps --max-pixels 200` and checked by eye; the measured count goes in the PR. Fallback: snap the camera and sprite positions to whole pixels, a deliberate re-baseline the owner approves. |
| **Float order** with 63.9-px spacing (A6 camera): today positions add up through repeated `+=`, a camera adds up once | Identical before walking; after walking, at most 0.01% of pixels, checked by eye. Snapping the camera to whole pixels is a separate, deliberate re-baseline only if the owner wants it. |
| **GL 4.1 limits** | Only instancing, UBOs, FBOs, `glMapBufferRange` and orphaning. GLSL 410 has no `layout(binding)`, so samplers are set with `glUniform1i` as PTSD does. The 16-attribute limit is fine (`mat4` = 4). macOS caps at 4.1, so stay there. |
| **llvmpipe in CI** (Linux play scripts, Debug + `_GLIBCXX_ASSERTIONS`) | Fewer draws helps it. Its pixels can change with Mesa updates, so golden checks are **A/B within one CI run** (old exe artefact against new), not frames committed to git. If committed goldens are wanted later, give them a tolerance and keep them Linux-only. |
| **MinGW** | Nothing beyond GLEW, which already provides every call. The Optimus export needs `extern "C" __declspec(dllexport)`, which MinGW supports. |
| **Scripted determinism** | A5 removes the wall-clock animation; the pacer and overlay are inactive in scripts or drawn after `EndFrame`; particles use `RandomService`. |
| **Map parity** | Every step keeps `MapCatalog`/`MapLayout`/`DepthOrder` as the only placement and depth code; `check_map all` runs in every PR. `Map::Placed`'s camera subtraction changes in A6 and is tested by `map_parity.play`. |
| **Two renderers** (PTSD UI, engine map) | Accepted: UI z (about 90) is above every map z, so separate passes give the same result. The UI can move to the batcher later. |
| **Atlas memory** | A 2048² RGBA page is 16 MB; images too large are reported by name (A6 test). |
| **Exit 139 on shutdown** | Seen in 1 of 147 runs. Perf harnesses accept 139 after "PASSED" until the phase-4.5 audio fix lands. |

---

## 7. Fit with CLAUDE.md, and the docs that change

- **Engine and game kept apart:** renderer, camera, culling, lights and particles name no game concept; light data lives in `props.json`/`display.json`.
- **Pure classes for logic:** `ViewCull`, `AnimationClock`, `FramePacer`, `PresentRect`, `TextureAtlas`, `Camera`, `MapDrawList`, `RenderStats` and `ImageDiff` are pure and tested headlessly. None of them is a rule, so the `GameContext&` rule doesn't apply. Particles take `GameContext::Random()`.
- **Files and build:** new files go in `engine/files.cmake` (and `TEST_FILES`); no new warnings; **no new dependencies** (ImGui and glm already exist).
- **PTSD:** edited only in A2, with the change kept small and listed in CLAUDE.md, which also gets the existing undocumented changes.
- **Input and time:** the `GameInput` rule is restored for animation (A5).
- **Saves and schemas:** no save format change, so no `SAVE_VERSION`; `settings.json` only gains an additive field. No new rule kinds, so `--schema` and `RulesTest` are untouched.
- **Docs to update:**
  - CLAUDE.md §1: `--perf`, `--compare-dumps`, `PTSD_GL_DEBUG`, `--overlay`;
  - CLAUDE.md §3: a new "Rendering" subsection (batch, atlas, camera, culling, pacing, virtual screen); Input; "Local PTSD changes";
  - CLAUDE.md §6: measured numbers;
  - README roadmap table;
  - DETECTIVE_PLAN: a revised deferred list (below);
  - `docs/CONTENT.md`: lights and display settings;
  - `docs/ART.md`: the atlas limit.
- **Proposed revision of DETECTIVE_PLAN:64-66** (*owner decision*; the needs are now measured):
  - **camera culling:** do it (A4/A7; 1,000 NPCs shown: 23.3 ms (21.6-28.9); it partly exists already);
  - **profiling:** do it as built-in counters (A1/A9), with no external profiler;
  - **fixed timestep:** do it for real runs (A8; scripts already have it);
  - **still deferred:** map chunking (one mesh per map is enough to about 256²), spatial indexes, ECS (NPC logic is about 6 µs per NPC in Debug, 0.7-5% in callgrind) and hot reload (B's area).

---

## 8. The two kinds of authors

| | The owner (JSON, VS Code, git, CLI) | Non-programmers |
|---|---|---|
| **Need for performance work** | None at today's size: every real map runs under 16.7 ms even in Debug. A1-A4 still pay off: CI time, loading while iterating, numbers for decisions. | Same engine. They notice stutter and slow loading more, and they build bigger maps without knowing the costs, so A4-A7 become required, not optional. |
| **Window and display** | Fixed 1280x720 is acceptable; A8 is optional. | A8 is required: resizable or fullscreen, integer scaling, DPI awareness, vsync, and a Settings screen (resolution, fullscreen, vsync) instead of flags. |
| **Diagnostics** | `PERF` lines, `--compare-dumps`, `expect render.*`, F1 overlay, `PTSD_GL_DEBUG`. | Overlay hidden behind a developer toggle. Plain-language failures through `SDL_ShowSimpleMessageBox`, e.g. "Your graphics driver doesn't support OpenGL 4.1. Update it, or use the other graphics card", instead of a log line. Atlas errors name the picture: "props/Big.png is 4200x300; pictures can be at most 2048 wide". |
| **Lights and effects** | JSON fields in `props.json`/`display.json`, checked by `--check`. | Edited in B's editor; that is why A10 includes a CPU light approximation in `MapRender`, so the editor can show lights. |
| **Step order** | A1 → A2 → A3 → A4 → A5; A6/A7 only if bigger maps or crowds are wanted; A9 any time. | A1-A8 in order, A9 hidden, A10 when the editor can place lights. |

The design works for either answer. Only A8's settings screen, the error wording and the A10 editor hookup depend on it.

**Questions for the owner:**
1. Does "beyond SDL2's limit" mean **scale** (bigger maps, crowds) or **look** (lights, rain, post-effects) first?
2. Which hardware must it run on? Old integrated GPUs or macOS keep us on GL 4.1, which this plan respects; and is a fixed timestep in real play acceptable?

---

## 9. Interfaces with B and C

**Gives to B:**
- **The canvas technique.** A delivers `PixelRect MapPreview::DirtyRect(const Scene&, const std::vector<glm::ivec2>& cells)`, `void MapPreview::RenderRect(const Scene&, const RenderOptions&, PixelRect, Rgba& into)` and `void MapViewer::UploadRect(PixelRect)` (`glTexSubImage2D`). B calls them from `MapViewerModel::Do` once its latency numbers show the need. My data point: the whole-NTUT CPU render takes 349 ms (tool's figure).
- **Fallback:** a GPU canvas through A6's `SpriteBatch`, fed from `Scene` sprites, so `MapCatalog`/`MapLayout`/`DepthOrder` stay the only source.
- **Play-from-here:** A8 keeps `--script` without `--hidden` working in a resizable window, and the fixed timestep makes the launched game behave like scripts.

**Needs from B:** the edit-latency budget (e.g. drag-paint ≤16 ms on NTUT). If B adds per-instance NPCs, A is unaffected (sprites are sprites), and the atlas includes any sprite B's importer adds (its size limit appears in B's import checks).

**Gives to C:** `DevOverlay::AddPane(std::string name, std::function<void(DevContext&)>)` with `struct DevContext {GameContext& game; Rules& rules; ActionScreen& screen; const RenderStats& stats;}`. Panes are drawn after `EndFrame` (never in dumps), are off in scripted runs unless `--overlay`, and get keyboard and mouse through A9's event watch. C specifies the story pane's content; A owns hosting, input and the toggle.

**Needs from C:** nothing for rendering. If situations want "the camera on X" for screenshots, A6's `Camera` can be set by an effect, but that would be a rule kind registered with `Describe`, owned by C.

**Disagreements and corrections (kept separate):**
- the map sizes in the brief (§0 and cross-cutting note 13: 50x66, 56x36) are really 50x67 and 56x37;
- the stale lines in the improvements brief (`NPC.cpp:72/108`) and in `MapLayout.hpp:25`;
- "camera culling deferred" isn't accurate (tiles and props are already culled);
- I recommend **against** committing GPU-specific golden frames to git; A/B comparison inside CI and locally is more robust on llvmpipe.

Files in `analysis\A\`: `report.md`, `times.txt` (raw), `summary.txt`, `count.py`, `mkstress.py`, `timeit.sh`, the `*.play` scripts, `a2_ptsd_prototype.patch`, and `runs/` (reports, dumps, logs).

---

**Round 2 changes** (after review A_round1):
- **Timings.**
  - New interleaved runs: NTUT, 1,800 frames, grade and no grade; 1,000 NPCs shown and hidden, 1,800 frames.
  - Every figure now gives median (min-max) of per-run pairs.
  - The noise caveat is restated to the measured spread.
  - Grade cost: 0-1.3 ms, not resolved more finely.
  - Ranges for the per-object (1.20-1.31 µs) and per-draw (5-16 µs) derivations.
- **Atlas input corrected:** 392 files / 1.11 Mpx for the detective game, 552 / 1.19 Mpx for all three games. Round 1 counted every file twice.
- **Idle dumps.** The "idle dumps are safe" statement is corrected for the NTUT car. Note: it has one frame today (`Vehicle.cpp:72`), so its pixels don't vary yet. `Vehicle` and `Player` are added to A5, and the car to `walk_frames.play`.
- **Steps.**
  - Exact local A/B dump procedure.
  - The CI dump comparison is owned by A1: informational, based on the `playtest-linux` artifact of the latest green `main`.
  - A1 counts in the engine; `drawCalls` moves to A2.
  - A8 has `--window WxH` with `ParseWindowSize` and tests, the `App::Step`/`App::Draw` split, and the `StepInput` key-edge rule with tests. A8 is resized to 4.5 days.
- **Risks.** The atlas texel-boundary risk, with the `texelFetch` mitigation and a bounded `--max-pixels`. The ground-first equal-z (0.1) item/tile case, with a scan showing it doesn't occur today, and items moved to their `items.json` z.
