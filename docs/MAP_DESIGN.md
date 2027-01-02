# Designing better maps with an AI

How an AI agent should design maps and map art on this engine, learnt from what went wrong in the first version of
[Exit Zero](../games/exit_zero/README.md) (spoilers below). Written 2026-12-31 from four studies: a critique of the art, a study of
pixel-art craft, one of station layout, and one of how AI agents design levels. **Applied so far (2026-12-31): the first screen of section 7,
waiting for approval, and with it the new walls and exits in the whole Concourse.** The descriptions and numbers below are of the first version.

Claims from outside have a link. Numbers called *measured* come from the game's own files or screenshots. Everything else, thresholds
included, is judgement: a place to start, to be adjusted on screens a person likes.

## In short

1. **The maps work, but they don't read.** Every door opens and every mission can be finished, and that is all the checks ever asked.
2. **Exits are the worst part.** Side and downward stairs are one tile of equal stripes, without rails, frame or sign: they look like vents.
3. **Walls only exist to the north.** The other three sides are a thin line against navy.
4. **Props say what they are, not why they're there.** They were placed one at a time by coordinate, mostly without a shadow.
5. **The cause was the order of work.** All eight maps were built before anybody looked hard at one screen.
   The remedy is to finish **one screen**, have a person approve it, and only then copy it.

![Twelve exits of the first version](../ScreenShots/exit-zero-doors-before.png)

*Twelve spots by exits, as the player sees them. Find the way out in each.*

## 1. What is wrong now

### Doors

| Kind | Reads as a way through? | Why |
| --- | --- | --- |
| Side stairs (`StairsWest`, `StairsEast`) | No | Upright bars: a radiator or a fence |
| Stairs down (`StairsDown`) | Barely | One tile deep, closed off by the wall's rim: a doormat or a grate |
| Stairs in a north wall (`StairsHi`, `StairsLo`) | Partly | No frame or rails, and striped like the closed shutters |
| The four shutters | Closed, as they should be | But the game talks about "the third", and none has a number |
| The old station front, Exit 0 | **Yes** | Frame, dark inside, light on the floor, a name above |

Many exits have no sign saying where they lead. Worse, the best-drawn stairs in the game (`ExitStairs`, with sky and yellow rails)
stand at exits the player can only talk to.

### Walls and empty space

North walls are good: cap, coloured stripe, skirting. East, west and south edges are a 3-pixel rim, the same in the hall, the mall and
the passages. No wall throws a shadow.

Flat navy, share of the screen, *measured*:

| Screen | Navy |
| --- | --- |
| Way to the north passages (Concourse) | 67% |
| Lockers (Concourse) | 61% |
| The guard (Concourse) | 56% |
| Way to the blue platform (Mall) | 50% |
| The crossing (Passages) | 28% |
| Middle of the hall (Concourse) | 15% |

A dark surround isn't wrong in itself: [good interiors use one](https://www.slynyrd.com/blog/2021/11/30/pixelblog-35-top-down-interiors).
It's wrong when the walls have no thickness and the dark fills half the screen. The platforms and the plaza don't have the problem.

### Props

- **Weakest:** bin (reads as a locker), bench (two floating planks), ticket gates (no flaps or arrows), ladder, barrier, crates, lockers.
  The bookshop has a bug: each shelf is all one colour, because `shelves()` in `station.mjs` steps through five colours five at a time.
- **Strongest:** noodle stall, both clocks, information desk, trains. Each has a clear outline, a base, and something only it has.
- Some props have a hard black oval under them and others nothing, so half of them float.
- Nothing shows use: no scuffs, lost gloves, queue marks or handwritten notes. The same plant, bin and posters are everywhere.

### Layout

| Map | Loops | Dead ends worth walking | Cells with nothing to use on screen |
| --- | --- | --- | --- |
| Concourse | **0** | the lockers, barely | 26% |
| Mall | 4 | 2 of 2 | 26% |
| Passages | 3 | **1 of 8** | **68%** |
| OldPassage | 0 | **0 of 5** | 100% |

*Measured; dead ends are those of five cells or more.*

- The station as a whole loops well. The tiring part is inside the maps.
- In the hall, two nooks almost touch the main floor. The red platform's door to the south mall door is 58 steps, and 32 with one wall opened.
- **Two pairs of doors turn the player round** (Concourse 66,12 ↔ Passages 62,9, and Mall 12,32 ↔ Passages 12,22): walk out north, arrive walking
  south. That isn't a maze, it's a broken map in the player's head.
- The first map has no direction sign, and no exit is in view from where the game starts.
- **Keep the crossing** (Passages 38-45, 24-30): four coloured lines, Old Gu, a ladder and a help point on one screen. It's the best place in the game.

## 2. Rules for the art

### Exits

1. **An exit breaks the wall.** A gap, a jamb on each side, the floor running through it, a mat, a sign. For the hard ones, south and side, make the
   gap two cells wide. In Pokémon Emerald, [512 of 1,306 warps are two-cell mats on the inside of a building](https://blakecrosley.com/blog/pixel-art-structures-on-iphone).
2. **Stairs are treads, rails and a fade.** About four treads to a tile, each a lit edge over a darker riser; a rail down both sides; darker step by step
   toward the far end, over two tiles or more. Equal stripes always read as a vent.
3. **Every exit says where it leads, beside the exit.** Line badge, name or number, arrow. One colour means one thing in the whole game.
4. **The best picture goes to the real thing.** If one staircase is prettier than the rest, it must be one that can be used.

### Walls

5. **A wall is two surfaces,** a top and a face, clearly different in brightness. Which one is lighter doesn't matter: [artists do it both ways](https://www.slynyrd.com/blog/2023/7/21/pixelblog-45-bricks-walls-doors-and-more).
6. **All four sides have thickness.** North: two tiles. Sides: a cap of about 6 pixels. South: about 5 pixels of cap and 4 of face. Each in its area's own material.
7. **Ends and corners get a post,** and so does any place where a stripe changes colour.
8. **Darken the floor's top 3-4 pixels under a wall.** Keep shadows [conservative](https://www.slynyrd.com/blog/2023/3/26/pixelblog-43-top-down-tiles-part-2), never longer than a tile.

### Props

9. **Outline first.** Filled with one flat colour, is it still recognisable? If not, redraw it before adding detail.
10. **Every prop shows a top and a front, and stands on a soft shadow** in a darker shade of its floor. No black ovals.
11. **Floor quietest, then walls, then props, then people and exits.** Check on a blurred grey copy of the screen.
12. **Shades change hue,** cooler in the dark and warmer in the light. Outlines are a dark version of the prop's own colour.

### Charm

13. **Place things as people would have left them.** Showing [what happened here](https://www.gamedeveloper.com/design/environmental-storytelling) does more than another plant:
    a wet-floor sign by a drip, an umbrella on a bench, a queue worn into the tiles, Old Gu's handwriting on a wall.
14. **Group props around a reason,** about three together, and leave the floor between groups empty.
15. **Each room gets one small story, one thing found nowhere else, and one thing that moves.**

## 3. Rules for the layout

1. **Draw the graph before the map:** places, joins, locks, and one landmark for each place. A hub has a loop; a maze has at least three.
2. **Plan in screens.** The player sees about 20 x 11 cells. Each such block has a purpose, a focal point and visible exits. Neighbours share a wall
   instead of floating in rock.
3. **A dead end pays, or it goes.** A joke, a cat or a scrap of paper is enough. After the climax there are none without a reward.
4. **Help at every junction:** a sign, floor line, landmark or door in view. Repeated corridors without landmarks are a known failure, ["The Same Damn Corridor"](https://gamedeveloper.com/game-platforms/post-gdc-i-rainbow-six-i-s-upton-talks-landscaping-game-worlds).
5. **Let the signs lie, never the doors.** Shinjuku has a sign with [the same arrow for the East and West exits](https://soranews24.com/2020/02/26/crazy-photo-shows-how-tokyos-shinjuku-station-can-be-as-confusing-as-a-video-game-dungeon/), and that's funny.
   Walking out north and arriving southbound isn't.
6. **The way back is shorter than the way there,** by a short cut that opens from the far side.
7. **One blocked obvious route beats ten corridors.** On Persona 5's first commute [the direct way is closed](https://www.gamerguides.com/persona-5/guide/story-walkthrough/april/the-awakening) and the detour is the maze.

Taipei Main's redesign faced dense columns that cut off the view, and [turned them into lit signs](https://tdri.org.tw/en/news/661). Our pillars could do that too.

## 4. How an AI should work

What is known about AI and maps:

- **It loses track of large grids.** On grid tasks given as text, accuracy [fell 42.7% on average](https://arxiv.org/abs/2510.20198) as they grew. So never plan a map of 82 x 56 as raw coordinates.
- **It places things better relative to other things.** In 3D scenes, people [preferred that](https://arxiv.org/abs/2504.05482) to the systems it was compared with.
- **It corrects itself badly** [without outside feedback](https://arxiv.org/abs/2310.01798). Use a tool's measurement, a fresh pair of eyes, or a person.
- **Looking at a picture helps, mostly the first time.** On web pages the gain was [4.9% after one round and 6.1% after three](https://arxiv.org/html/2604.05839). After two or three rounds, ask a person.

### The steps

| Step | What it makes | Before going on |
| --- | --- | --- |
| 1. References | 5-8 pictures, and notes on what makes each thing recognisable | **A person** agrees on the direction |
| 2. Graph | Places, loops, locks, landmarks | Every mission can be done in any order |
| 3. Screen plan | Blocks of 20 x 11 with purpose, focal point, exits | No block without a purpose |
| 4. Grey maps | Plain tiles, walls and doors | `--check` is clean; empty space within its limit |
| 5. **One finished screen** | Walls on all sides, stairs in four directions, a door, five props | The naming test passes, and **a person** approves |
| 6. Groups | Named sets: "stairs + rail + sign", "bench + bin + machine" | Each looked at in a map, not on a sheet |
| 7. Dressing | Groups placed relative to walls and doors; 2-3 versions of important screens | **A person** picks |
| 8. Criticism | Screenshots of fixed spots, at most five named faults each | Two or three rounds, no more |
| 9. Lock | Play scripts and before/after pictures | All pass |

**The naming test:** give a screenshot to an agent that knows nothing about the game and ask, "Name every object. Where can I leave, and where does each exit go?"
What it gets wrong is what the player gets wrong. If it gets everything right, that's a good sign, not proof.

**Comparing two versions:** show them side by side, then again with the order swapped. If the answer changes, it's a tie: ask a person.

## 5. Checks worth writing

`--check` says whether a map works. These would say whether it might read. All should warn, not fail.

| Check | Warns when |
| --- | --- |
| Empty space | over 35% of the view from a cell is void, unless it's meant |
| Exit cues | a door has no frame, or no sign within 3 cells |
| Door direction | going through a door turns the player round |
| Wall sides | floor meets void without a proper edge or corner tile |
| Loops | a hub has none, a maze fewer than three |
| Dead ends | one of 5+ cells has nothing usable within 4 cells |
| Dull stretches | over 25 cells of walking with nothing to use in view |
| Junctions | no sign, line, landmark or door in view |
| Lonely props | a prop touches no wall and belongs to no group |
| Contrast | a prop's edge is about as bright as its floor |

Write the first four first: they cover the complaints that started this. No check can judge charm, mood, or whether being lost is fun.

## 6. What the engine allows

All of section 7 can be done **without changing the engine**.

- **Exit art goes in the ground layer.** The props layer holds one id per cell, and a doorway's is taken by the door itself (`990`). The ground under and beyond it is free,
  so stairs can be as deep as we like.
- **Shadows, scuffs and stickers** are floor tiles with the mark drawn in: there is only one ground layer.
- **Props can move:** `"animMode": "LOOP"` with several `textures` and a `frameDelay`. Exit Zero doesn't use this yet. Tiles can't, except the built-in water.
- **Lamps and glowing machines** need the map listed under `lighting` in `display.json`.
- **Nobody can walk down the stairs:** the player bumps the door's cell and the map changes. Walking in would be engine work.
- Props wider than about 12 cells appear late at the screen's edge.
- `--map-image` gives three draw-order warnings for Exit Zero that `--check` doesn't show (GreenPlatform 53,12; Passages 39,23; RedPlatform 34,8). Fix them on the way.

## 7. What to change in Exit Zero

### First: one screen

The hall's south-west corner around **Concourse 13-24, 32-42**: it has the lockers, a downward exit without a sign, 61% navy, and the wall to open. Make it as good as we can,
then stop and look at it together. Everything after copies it.

![Before and after](../ScreenShots/exit-zero-lockers-before-after.png)

*Left before, right after. The nook is wider and opens to the hall; flat navy went from 61% to 37% by the lockers. The way to the north passages is still 64%:
that is layout, not art.*

### Then the art, everywhere

1. Side and downward stairs: two tiles deep, with treads, rails and fade.
2. A frame for stairs in north walls, so that they stop looking like shutters.
3. A sign on every exit, and numbers 1 to 4 on the shutters.
4. A mat in front of every exit: yellow tactile strip and an arrow in the line's colour.
5. Wall caps on the south and the sides, in marble, pink brick, white tile and old brick.
6. Shadows under walls, posts at their ends.
7. One soft shadow for all props.
8. Redraw the bench, bin, gates, ladder, barrier, crates and lockers; fix the bookshelves.
9. The lived-in set: floor marks, umbrella stand, departure board, stamp desk, a station cat.
10. Things that move: departure board, vending machines, noodle steam, the clocks' hands.

### Then the layout

1. Concourse: open **23-24, 36-40**. Red platform to the south mall door: 58 → 32 steps.
2. Concourse: open **56-57, 36-39**. Red platform to the south passages door: 64 → 28.
3. Passages: keep about four of the seven empty dead ends and put something in each; wall off the rest.
4. Passages: open **64-65, 40-43**, a short cut from the green platform to the crossing (55 → 41).
5. GreenPlatform: a stair at the far east end back to the hall, opened from the inside once the arrow is found.
6. RedPlatform: signs to both ways out, in view from the start.
7. Passages: a different large landmark in each quarter.
8. Turn the two reversed pairs of doors the right way.
9. Mall: signs at 12,32 and 65,43.
10. OldPassage: two branches instead of five, each with a memory of the old station.

After every cut, repaint the walls and run `--check` and the three play scripts, whose coordinates may need moving.

### To decide first

**Where do the maps live?** Decided for now: in `games/exit_zero/tools/build_maps.mjs`, until the layout is approved. Then the script goes and the editor takes over.
Until then, changes made in the editor are lost when the script runs.

## 8. How sure we are

- **Checked twice:** the navy shares, the walking distances for the first two cuts, both reversed pairs of doors, the bookshelf bug, and the engine's limits.
- **Measured once,** by one agent's script: loops, dead ends, "nothing to use", and the third cut. Decoration counted as nothing to use.
- **Craft advice, not experiments.** The art rules come from working artists. Nobody has tested them on players, and some rest on one artist's picture.
- **Thin:** Persona 5, where only fan guides and travel pages turned up, nothing useful on its Shinjuku station; and anything about AI drawing tile maps, where the evidence comes from
  neighbouring fields.
- **Missing:** a person playing it. Ask a new player "which way is the hall?" at five random spots. That's worth more than everything above.

More sources used: [LimeZu on walls](https://limezu.itch.io/moderninteriors/devlog/209960/tutorial-how-to-walls), the [LPC style guide](https://lpc.opengameart.org/static/LPC-Style-Guide/build/styleguide.html)
(shadows, outlines, shades), [The Level Design Book](https://book.leveldesignbook.com/process/blockout/wayfinding) (signs), [Dormans](https://www.pcgworkshop.com/archive/dormans2010adventures.pdf) (mission before
space), [a guide to Taipei Main](https://www.taiwanobsessed.com/taipei-main-station/).
