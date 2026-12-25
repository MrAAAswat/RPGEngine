# Progress on "complete all the remaining features" (2026-12-24)

User asked (after phase 20): "let's complete all the remaining features" = PLAN.md phases 21-41.
Owner decisions: 34 + 35 are core (anyone authors). Others: PLAN.md section 4 defaults.
Rules: one branch per phase chained from the previous; don't push (push question unanswered);
leave Resources/maps/wood_props.csv (user's uncommitted prop 58) out of every commit.

| Phase | Branch | Commit | Tests after | Notes |
|---|---|---|---|---|
| 20 | phase20/play-from-here | d80c53a | 476 | done before this request |
| 21 | phase21/editor-latency | cf675ba | 484 | NTUT p95 283->45 ms, BIG200 427->210 ms; pixel-exact partial redraw |
| 22 | phase22/story-module | 9b53e29 | 499 | story.json + Story module; The Finals 16 situations; --check/--map-image follow assets-from |
| 23 | phase23/story-view | b35fcc9 | 508 | --story-view: situations on a timeline, derived view without story.json, Open in VS Code |
| 24 | phase24/studio-shell | 32d8de2 | 514 | studio: docked Map/Story/Palette/Inspector/Problems/History, Reveal, studio.ini, --select/--reveal |
| 25 | phase25/story-edit | 039ba41 | 531 | story editing: EDIT in Story panel, StoryEditor, rename flag across files + "was", new situation/flag/trigger, build copy refused |
| 26 | phase26/palette-selection | 3f371d6 | 549 | palette tabs by name + drag/drop, rectangle select, MoveMany/DeleteMany/Copy/Stamp, EditorKeys, problem marks, first-run guide in studio.ini |
| 27 | phase27/story-search | 10f8d4f | 573 | StorySearch: every order that matters (Order analysis + saturation + read memo), lockout warnings with recipes in --check; Finals 15 states ~5 s; LP every order capped 1000 (take_back opaque) |
| 28 | phase28/story-scripts | 9652075 | 585 | ways to each situation (trim by reads, drop-and-replay), StoryScript (talk/interact/answer/settle), Play this situation, --story-scripts + CI step; 13/13 Finals scripts pass in game; entered-map rule |
| 29 | phase29/zones-tool | 1a0aa22 | 594 | ZoneEditor (grips, add/change/rename-with-triggers/remove via JsonEdit), Zones tool key Z, TriggerNote on x,y triggers, --tool; JsonEdit only-entry removal fix |
| 30 | phase30/ptsd-hot-path | 9568391 | 598 | PTSD: u_UVRect/validate/texture-limit once, GL debug on PTSD_GL_DEBUG, renderer draw list (visible+drawable, stable z, last added on top), RemoveChildren, LastFrame/render.drawCalls; NTUT p50 10→4.2 ms; seams-only dump diffs |
| 31 | phase31/load-memory | 19324e5 | 598 | ClearMap via RemoveChildren, props from image store (NTUT 488→48 textures), water lazily once, NPC FileExists cached + warn once; NTUT round trip 222-248→27-56 ms, BIG200 3 trips 53.9→1.0-1.5 s; load_cycle.play, render.sceneObjects |
| 32 | phase32/cull-npcs | b65da62 | 605 | ViewCull (window, InView, margins moved), NPC SetInView/ApplyVisibility, items culled by size; 1000 NPCs p50 14→7 ms, 1010→81 drawn; culling.play; render_counts/load_cycle NTUT counts updated |
| 33 | phase33/anim-clock | 5cbc036 | 612 | SpriteAnimation/AnimationClock (DeltaMs, store frames) for NPC/player/car/water; deterministic walk frames (exam_office 3 runs same), walk_frames.play x2 in CI; water on DeltaMs (same frames in scripts); 1000-NPC load 2.5 s→0.16 s |
| 34 | phase34/novice-pack | 3a81429 + docs | 624 | SpriteImport (facing/step/name from file names, exact-case clash refused), Import pictures form (People tab, New person, dropped files, --import), View > Simple mode (--simple), FriendlyErrors (npcs/triggers/zones checks and map warnings in words); dumps identical to 33 |
| 35 | phase35/dialogue-canvas | 0b15fa4 | 633 | DialogueGraph + DialogueEditor (rename node with every arrow, lines/then/goto, choices, present, start, add/remove node; dangling refused, unreached warned), dialogue canvas in the Story panel (--select dialogue:ID[#/nodes/N], --form node); every tree of 3 games round-trips |
| 36 | phase36/batched-renderer | 321c3b1 | 648 | TextureAtlas (shelves, texelFetch at the GPU's own texel: uv cut to 22 bits), Camera, MapDrawList, SpriteBatch, MapRenderer; items' z from items.json; NTUT 496 draw calls → 1, p50 3.4-4.3 → 0.93-1.00 ms; all 61 dumps identical (gate allowed 200 px); batched_map.play, render_counts/load_cycle drawCalls updated |
| 37 | phase37/static-ground | 06a71a4 | 652 | MapGroundMesh (x per column, y per row moved by each step: the same floats), ground buffer uploaded once a load (SetGround) + shader reading places from a TBO and the water frame from a uniform, z-groups as sprites in the order, culled by whole rows; BIG200 p50 7.4-9.1 → 0.69-0.74 ms (walking 5.8-8.7 → 0.78-0.92), BIG100 2.3-2.5 → 0.63-0.77, NTUT 1.2-1.5 → 0.78-0.91; NTUT 4 draw calls (1 in 36); all 66 dumps identical to 36 (also the tile-by-tile fallback); static_ground.play |
| 38 | phase38/pacing-window | a29978f | 669 | App::Step/Draw; FramePacer (60 Hz accumulator, 0.5 ms vsync snap, max 5 steps) + StepInput (press kept until a step uses it) in real play, vsync on; virtual 1280x720 picture (ScreenTarget: back buffer corner while the window is >= 1280x720, FBO below; an FBO changed every dump on Intel), PresentRect fit (default)/integer; resizable DPI-aware window, --window WxH, F11, settings.json display + 3 Settings rows; dumps SAME (but title_settings: new rows) and SAME at --window 1920x1080; display_settings.play |
| 39 | phase39/dev-overlay | (this commit) | 672 | DevOverlay (pane registry, F1 / --overlay, off in scripts unless asked, hosted after EndFrame and the grade: never in dumps; SDL event watch + GameInput::SetKeysTaken), DevPanes (frame times, drawing, game state, events via GameContext::KeepRecent), --overlay-shot; all 19 scripts' dumps SAME with and without --overlay, and as phase 34's |
