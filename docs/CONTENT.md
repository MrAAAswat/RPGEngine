# Making content

How to add NPCs, clues, triggers and maps, and check them. Written for people and for AI
agents: every step ends with a command whose output says whether it worked.

## The tools

All of them run without opening the game window.

| Command | What it does |
| --- | --- |
| `RPGEngine --check` | Checks all content: NPCs, dialogues, triggers, the story's outline, items, ids, maps, warps, display, pictures (the screens' in `UI/` too), music files, what the player can't get to on foot, and what one order of play can miss for good. Prints `file: where: problem` per problem, as it finds them. Exit code 0: OK. 1: there are problems. 3: no problems found, but not everything was checked; the last line starts with `INCOMPLETE` and says what is left. A value of the wrong type (text where a number belongs, `null`) is a problem that names the file, the entry and the field. Lines starting with `warning:` don't count as problems: they are probable mistakes, such as a door no warp uses. `--check DIR` checks another `Resources/` folder (exit code 2 if there is no such folder); `--check --full` plays the story without a limit, which can take minutes. |
| `RPGEngine --story-report [FILE.md]` | For every flag, clue, item and situation: what sets it, what reads it, what clears it (story.json and the game's own files, such as case.json, included). Also which NPC starts each dialogue tree, every trigger and what it waits for, fields that do nothing (a `flagOnInteract` on an NPC without `sightRange`), things that are read but never set (content nobody can reach) and a Mermaid graph. |
| `RPGEngine --map-text MAP` | Prints a map as text: `.` floor, `#` wall, `X` solid prop, `N` NPC, `i` item, `W` warp, and a legend with each NPC's id and first line. |
| `RPGEngine --map-image MAP` | Draws the map as the game does into `mapview/<Map>.png`, with invisible walls, doors, warps, coordinates and a legend of the ids used. `MAP` can be the map's CSV file, or `all`. Prints each problem with its file, line and column; exit code 1 if there are errors. Options: `--out PATH`, `--scale 1..8`, `--plain` (art only), `--no-grade` (colour), `--camera X,Y` (outlines what the screen shows with the player at that cell, and prints those cells). |
| `RPGEngine --map-view MAP` | Opens the studio: a window with the same picture, redrawn when you save the map or its data, and panels around it (the story, a palette, an inspector, problems, the history of your changes) that you can move, close and open again from **View**. `--screenshot FILE` saves the window as a PNG and quits; with it, `--at X,Y` points at a cell and `--camera X,Y` also turns on **screen**. `--select ID` opens it on the Story panel with that selected, `--reveal npc:101` (or `zone:`, `trigger:`, `dialogue:`, `map:NAME#/row/col`) shows where that is on the map. |
| `RPGEngine --map-view MAP --edit` | The same window, ready to place props and walls. With `--screenshot`, `--prop ID` or `--tile ID` shows that in hand at the `--at` cell. |
| `RPGENGINE_RESOURCE_DIR=games/lost_property/Resources LostProperty --map-view MAP --edit` | Another game's maps, in its own folder. The copy in the build folder refuses edits (the next build would overwrite them) unless you pass `--edit-copy`. The sample game's folder has no pictures of its own, and Lost Property's no fonts: their `assets-from.txt` lets the viewer, and the game run on that folder (**Play from here**), take them from the main game's `Resources/`. |
| `RPGEngine --story-view` | Opens a window with the story: story.json's situations as blocks on a timeline, one lane per quest, joined where one comes after another (without a story.json: the flags, items and conversations, joined where one leads to another). Click a block or a name to see what it waits for and every place that sets or reads it; click a place to open it in VS Code (right-click copies `file:line:col`). A red `!` marks what can never be reached. It reads the files again when you save them. **EDIT** (or `--edit`) changes the story there: see "Editing the story without JSON". `--select ID` (`situation:solved`, `flag:met_ta1`) opens with that selected; `--screenshot FILE` saves the window as a PNG and quits (`--form situation|ending|flag|rename|remove` with a form open; an ending: `--select ending:ID`, `--window 1280x1000` for a taller picture). |
| `RPGEngine --map-palette` | Draws every id you can place, at its real size around its anchor cell, into `mapview/palette.png`, and lists the free ids. |
| `RPGEngine --schema Resources/schemas` | Regenerates the JSON Schemas after a rule kind is added or changed (a test fails until you do). |
| `RPGEngine --script tests/play/X.play --hidden` | Plays a script and checks what happens on screen (see `engine/include/PlayScript.hpp`). |
| `RPGEngine --overlay` | Plays the game with the developer overlay over it: how long frames take, what was drawn, the money, items, flags set and cleared and each module's state (clues found, situations reached, triggers fired), and the last events with the frame each came in. In a Debug build F1 shows and hides it without `--overlay`. With the mouse over it the game gets no keys. It is drawn after a play script's checks, so it is never in a dump; `--script X.play --overlay-shot FILE.png` saves the last frame with it. |
| `RPGEngine --story-script SITUATION` | Prints a play script that plays from a new game until that situation of story.json is reached, then checks everything the game should hold. `--out FILE` writes it; `--play` ends it with the game in your hands instead. `--story-scripts DIR` writes one per situation. See "Playing from a moment of the story". |

`npcs.json`, `dialogues.json`, `clues.json`, `triggers.json` and `story.json` start with `"$schema"`, so VS Code (and other editors that read
JSON Schema) autocompletes condition and effect names, shows what each one does, and underlines
mistakes as you type.

## Words

- **Flag**: a named yes/no fact about the story (`took_case_file`). Set by effects, read by conditions.
- **Clue**: an entry of `Resources/data/clues.json` (`id`, `name`, `description`), added once with `add_clue`.
  The player reads it in the **Notebook** (start menu).
- **Condition**: a check, such as `{"flag": "met_ta1"}`. A list means all must hold; `any`, `not` combine them.
- **Effect**: a change, such as `{"set_flag": "x"}`, `{"give_item": "StudentCard"}`, `{"say": "..."}`.
  `{"if": [...], "then": [...], "else": [...]}` picks one branch.
- **Event**: something that happened (`MapEntered`, `NpcTalkedTo`, `DialogueEnded`, `ItemObtained`,
  `FlagChanged`, `PropExamined`, `ZoneEntered`, `SituationReached`, `ClueAdded`). **Triggers** react to events.
- **Situation**: a moment of the story in `Resources/data/story.json` ("the professor sealed it"),
  reached once its conditions hold, and from then on for good. **Quests** group them.

The full list, with arguments, is in `Resources/schemas/*.schema.json` (generated from the code).

## Recipes

### An NPC who says different things as the story moves on

In `Resources/data/npcs.json` (the first `dialogue` entry whose `if` holds is said):

```json
{
  "id": 141,
  "texture": "Student1",
  "dialogue": [
    { "if": [{ "flag": "questioned_witness" }], "lines": ["I told you everything I know."] },
    { "lines": ["I saw someone by the library at midnight.", "Tall. Grey coat."] }
  ],
  "then": [{ "set_flag": "questioned_witness" }]
}
```

Then place `141` where the NPC stands: in the map editor (**Place**, search `141`, click the cell), or in a
map's `_props.csv`. Check:
`RPGEngine --check` and `RPGEngine --map-text <Map>` (the NPC shows as `N` with its id).

### An NPC who looks different as the story moves on

`looks` in `npcs.json`: drawn as the first whose `if` holds, otherwise as `texture`. Each needs its
own `npcs/<texture>_Down.png` (and `_Up`, `_Left`, `_Right`).

```json
"texture": "Boy", "looks": [{ "if": [{ "flag": "rained_on" }], "texture": "Boy_Wet" }]
```

An item can have its own words when it is picked up: `"found": ["A jam jar, warm to the touch."]` in
`items.json`.

### A conversation with choices

When an NPC has more to say than a few lines, give it a dialogue id instead: `"dialogue": "porter"`.
The conversation is in `Resources/data/dialogues.json`:

```json
{
  "id": "porter",
  "start": [{ "if": [{ "flag": "met_porter" }], "node": "ask" }, { "node": "hello" }],
  "nodes": {
    "hello": { "lines": ["Evening. Mind the wet floor."], "then": [{ "set_flag": "met_porter" }], "goto": "ask" },
    "ask": {
      "lines": ["What is it?"],
      "choices": [
        { "text": "Where were you at ten?", "goto": "alibi" },
        { "text": "Is this your key?", "if": [{ "has_item": "ArchiveKey" }], "goto": "key" },
        { "text": "Good night." }
      ]
    },
    "alibi": { "lines": ["Right here. Ask the guard."], "goto": "ask" },
    "key": { "lines": ["...Where did you find that?"] }
  }
}
```

- `start` is a node, or a list: the first entry whose `if` holds.
- A node says its `lines`, runs `then`, and offers the `choices` whose `if` holds. Without choices it
  goes to `goto`; without `goto` the dialogue ends. The NPC's own `then` runs after that.
- `{"start_dialogue": "porter"}` opens a dialogue from any effect, for example a trigger.
  If several triggers each open something (a dialogue, a shop, a screen) at once, they come one after
  another, in the order of `triggers.json`; within one trigger's `then`, only the last `start_dialogue` counts.
- When it ends, the event `DialogueEnded` has the field `dialogue` (and `npc`, if it was one).

Check: `RPGEngine --check` (a `goto` to a missing node, a node nothing leads to). In a play script,
`expect choices [...]` and `expect choice "..."` see the menu (`tests/play/exam_office.play`).

**Without JSON:** in the map editor, **Edit this person...** and press **Let the player choose...**: what they
say becomes the question, with the answers "Yes." and "No." and a line for each, and the conversation opens for
you to change. It works for somebody who always says the same; for somebody who has a conversation, **open it**
goes there. Ctrl+Z in the map takes the whole thing back.

Any conversation: `RPGEngine --story-view --edit` (or the studio's Story tab with EDIT on), then pick the
conversation in the toolbar's list (or `--select dialogue:porter`). Each node is a box, each arrow a
`goto`, a choice (its words on it) or a thing shown (dashed). Click a box to change what it says (a line
each), what it does, where it goes, its choices and what showing each clue leads to; type a new name and
press Enter to rename it, and every arrow to it follows. **+ new node...** makes one after the selected
node's lines or as a new choice of it; **Take this node away** works once nothing leads to it. A red box
is one nothing leads to. Ctrl+Z takes any change back.

### Showing somebody a clue

Give the node `present`: a node for each clue that matters, and `default` for every other one. The
player gets the choice *Show a clue.* and picks from the clues found so far.

```json
"ask": {
  "lines": ["What is it?"],
  "choices": [{ "text": "Good night." }],
  "present": { "torn_letter": "caught", "default": "shrug" }
}
```

### Questioning someone gives a clue

First write the clue in `clues.json`: `{ "id": "grey_coat", "name": "A grey coat", "description": "..." }`.

Make the NPC set a flag (above), then turn the flag into a clue in `triggers.json`:

```json
{
  "id": "clue_grey_coat",
  "on": "FlagChanged", "flag": "questioned_witness", "value": true,
  "once": true,
  "then": [{ "add_clue": "grey_coat" }, { "say": "Noted: a tall figure in a grey coat." }]
}
```

Check: `RPGEngine --story-report` lists `grey_coat` as set by the trigger. To see it in the game,
a play script can do `flag questioned_witness` and `expect modules.casebook.clues ["grey_coat"]`
(see `tests/play/clues.play`).

### The case: suspects, proof and endings

`Resources/data/case.json` holds the whole solution. A suspect's `if` says when they can be accused (and
when they appear on the notebook's people page). `proof` lists the clues that all have to be shown;
`maxClues` is how many the player may show.

| Outcome | When |
| --- | --- |
| `solved` | the culprit, and every clue of `proof` was shown |
| `weak` | the culprit, but some proof is missing |
| `wrong` | anyone else |

Each has a `title` and `lines` under `endings`. `"goOn": true` sends the player back into the game;
otherwise the game is over and the title screen comes back. Start an accusation with
`{ "open_screen": "accusation" }` (the Chief does, in the dialogue `chief_accusation`), and react to a
failed one with the condition `{ "case_outcome": "weak" }`.

`--check` also works out what a player could ever reach from the start map, and reports a clue nobody can
find, a culprit who can never be accused and a proof that can't be had. It is generous (it ignores the order
of things and walls inside a map), so what it reports is really broken. Walls are judged one map at a time: an item, a
person who does something, or a zone or cell a trigger waits for is a problem if the player can't walk to it.
So is a door they can't walk to (see *A door between two maps*). A file that can't be read is said once and
first; what follows from it, such as clues nobody can find, comes after.

Order is what the next check is about: `--check` plays the story from a new game, on the game's own rules,
in every order that can matter, and warns about anything one order of play misses for good. That can be a
clue, a flag, an item, a situation or a screen that some order gets while another reaches a point from which
nothing can give it any more. The warning says where the thing is given, then the steps that lose it:

```
warning: triggers.json: trigger "first_clue" then: the clue "ta_handed_over_card" can be missed for good: a player who does this can never get it any more: talk to NPC 116 on StartLab; then talk to NPC 119 on StartLab
```

(That is phase 12's bug, put back to try it: the TA gave their clue only to someone without a card.) Fix it
by giving the thing another way after that point (an `else`, another way into a dialogue). If the story
means it, the warning stays: warnings don't fail `--check`. Steps whose order can't matter are taken at once,
which keeps the search to seconds. The search runs only when there are no problems, ignores walls inside a
map, buys nothing in shops, and opens a screen without playing it.

When it couldn't try everything, `--check` ends with `INCOMPLETE: ...` and exit code 3 instead of OK:

- **It stopped** after 14,000 moves (about 10 seconds), and names what kept it busy, often an item somebody
  hands out every time: give it once (a flag). `--check --full` plays on. A game with an effect that can't
  say what it changes has every order tried, up to 1,000 states, and the line names the effect.
- **It didn't follow a way to its end**, such as a conversation more than 12 choices deep.
- **A shop sells something a rule asks for.** The line names the item and who sells it. A trigger on `ItemObtained`
  asks for it too.
- **The player can sell something a rule asks for**, in any shop, and might then never get it back. Leave out the
  `sellPrice` of a thing the story needs.

A warning that says something "**may** be missed for good" is one of these: a way that wasn't followed, or
something bought, could still give it.

### Playing from a moment of the story

In the story view (or the studio's Story tab), select a situation and press **Play this situation**. The game
opens, plays itself from a new game until the story reaches that situation, and gives you the keyboard. It
goes the shortest way the story search found, with only the steps the situation needs: it warps from map to
map (past roadblocks and walls, which the search doesn't see, so it doesn't prove a place can be walked to), talks to people and picks the answers that matter.
The script is `mapview/play/<situation>.play`, and the game's saves go to `mapview/play/run/user`, so yours
are never touched. A situation that only playing a screen reaches, such as an ending after the accusation,
has no script, and the status line says so.

In the game itself, the developer overlay's **Story** pane (F1 in a Debug build, or `RPGEngine --overlay-pane
Story`) lists the situations reached, those that could come next with what each still needs ("still missing:
flag questioned_exam_clerk"), and a **set up** button by each: it puts the game where the story search's way
to that situation ends (flags, items, money, clues, triggers fired, situations reached), as loading a save
made there would, and leaves you where you stand. The first press searches for a few seconds.

`RPGEngine --story-scripts DIR` writes such a script for every situation, ending in checks of every flag,
clue, item and module the search says the game should hold. Run them with `RPGEngine --script DIR/X.play
--hidden`. CI runs them all on every push, so a change that makes the game and the story's rules disagree
fails there. The new commands they use work in your own scripts too:

```
talk 119                 # talk to NPC 119 on this map, as walking up to them and pressing Z does
answer "Show a clue."    # Z through the lines, then pick that choice (quoted: JSON)
interact 1 1             # what pressing Z facing cell 1,1 does: pick up, examine, talk
settle                   # Z until no dialogue is open and nobody is walking up
```

### An ending

Any game can end, without C++. The pages are in `story.json` (`situations` may be an empty list):

```json
{
  "$schema": "../schemas/story.schema.json",
  "situations": [],
  "endings": [
    { "id": "delivered", "title": "Delivered", "pages": [
        { "lines": ["The old man reads it twice.", "", "He puts the kettle on."] },
        { "if": [{ "flag": "picked_read_it" }], "lines": ["He never asks why the seal is broken."], "else": ["He thanks you for not asking."] } ] },
    { "id": "part_one", "title": "The end of part one", "goOn": true, "once": true, "pages": [{ "lines": ["Morning comes."] }] }
  ]
}
```

and the effect `{"ending": "delivered"}` shows them, wherever effects can be: an answer's or an NPC's
`then`, or a trigger (walking into a zone, coming to a map, getting an item, reaching a situation).

- After the last page **the game is over** and the title comes back. With `"goOn": true` the player
  goes on where they were. `"once": true` (only with `goOn`) shows it the first time only.
- The effect only asks. The conversation it stands in goes on to its last words, and a `say` or a
  `warp` beside it comes first; the pages open as soon as nothing else is open and the player stands.
- Asked for several at once, every one with `goOn` is shown, and then the first that ends the game.
- A page's `if` is decided when the pages open: what the same step took from the player is gone by
  then. With `else` both sides of a choice get their words; without it the page is left out.
- A page too long for the screen goes on on the next. An empty line (`""`) is an empty row.
- **An ending saves nothing.** A player who hasn't saved starts again.
- **Loading a save** comes to its map again, but a trigger that asks for an ending in its own `then`
  isn't fired by that (none of its effects run, and a `once` isn't used up): it works the next time the
  player comes there. An ending further on, such as in a conversation the map starts, does come: with a
  trigger that repeats, at every load there. And a situation that an older save had already reached
  when you added its ending sets nothing off: try it from a new game.
- `ends` on a situation is something else: it marks the last part of its quest, and doesn't end the game.
- In a play script an ending is `screen.name` `ending`, with `screen.id`, `title`, `lines`, `page` and
  `over` (it ends the game). `settle` turns the pages, and stops at one that ends the game.

`--check` warns about an ending nothing leads to, a page without words, one that may have only its title to
show, and a place an ending can never come from: another that ends the game always stands before it in the
same steps, or the person's conversation always takes the player to another map (a person's `then` is run
after the conversation, and they are gone by then). It fails on an ending whose way nobody can walk. The story search takes an ending as it takes `say` and plays on:
what a game over cuts off isn't noticed (a `note:` line says so).

**Without JSON:** **Endings...** in the story view (the studio's Story tab; **Game > Endings...** opens it there).

- **+ new ending...** asks for its title. Then write its pages: what each says, *only if* something holds,
  and what it says *otherwise*. **^** and **v** change their order.
- **Then**: the game is over, or the player goes on (*only the first time*, if you like).
- **It happens when the player...** talks to somebody, picks an answer in a conversation, walks into a
  zone, comes to a map, gets an item or reaches a moment of the story; *and only if* they have an item or
  picked a remembered choice, or not. **Add** writes it where it belongs, and **Where it happens** lists every
  place that leads there, also those written by hand: **show** goes to it, **x** takes it away. One that stands
  among other steps has no **x**: change it there.
- On somebody who has a conversation, *talks to* comes after it, whatever the player answered. For one
  answer only, take *picks an answer in a conversation*.
- **Look at the page** starts the game on it: a new game, so no save is touched. What the pages ask about has a
  tick each: tick what is so. What the game says because of these (a trigger on that flag, say) comes first.
  In a game that is over as it starts only that page can be looked at.
- If several endings stand on one person, they are asked from the top: put the one with an *only if* first.

Two endings in a new game, from the first click (`tests/play/endings` is what comes out):

1. On the map, EDIT on: put somebody down. **Edit this person...**, write what they ask, then **Let the player choose...**
2. In their conversation, write both answers. Under the one that can only be given with something, **+ condition**,
   *has item*; if it takes the thing, **+ effect**, *take item*. Tick **remember this choice**.
3. **Endings...**: **+ new ending...** twice. Each: its words, then *talks to somebody*, who, and *and only if the
   player* *has an item* for the one, *picked a remembered choice* for the other. **Add**.
4. **Look at the page** shows each; **Play** plays to them.

**Choices are flags.** An answer's `then` sets one (`picked_read_it`), and anything later asks for it:
an NPC's lines, who is there, a trigger, a page. List it in `story.json`'s `flags` with `"choice": true`:

```json
"flags": { "picked_read_it": { "about": "Read the letter on the way", "choice": true } }
```

One answer shuts out the other, which is what a choice is for; without `choice`, `--check` warns that each
"can be missed for good". If the question can be asked again, each answer's `then` also clears the others'
flags, so that the last answer counts.

**Without JSON:** tick **remember this choice** on the answer, in its conversation (EDIT on). It does all of the
above: the flag, its entry and, once a second answer has a tick, what clears the other. Under it, *Later* names
everybody and everything that asks about it. Where you can pick a flag (an ending's *and only if the player*
*picked a remembered choice*, a person's lines, a page), it is there from then on. The tick comes off once nothing
asks, and so does the answer itself (**x**), which takes its flag with it. Write the answer or its question anew,
and what the flag is said to mean follows, unless you wrote that yourself. `--check` warns about a listed flag
that something asks about and nothing sets. In the forms, the steps and conditions you need for this have plain words: *is remembered* (`flag`),
*isn't remembered* (`not_flag`), *has item* (`has_item`), *remember* (`set_flag`), *give item*, *take item*,
*say* and *show the ending*. In simple mode only the words are shown.

### The story's outline: situations and quests

`Resources/data/story.json` (optional) names the moments a story goes through and groups them in
quests. The game runs without it; with it, triggers can react to how far the story has come,
`--check` finds the parts of the story nobody can reach, and the story report lists them.

```json
{
  "$schema": "../schemas/story.schema.json",
  "quests": [{ "id": "the_finals", "title": "The Finals", "main": true }],
  "situations": [
    { "id": "folder_examined", "quest": "the_finals", "after": ["on_campus"],
      "title": "Sealed, and empty", "when": [{ "has_clue": "unbroken_seal" }] },
    { "id": "solved", "quest": "the_finals", "after": ["ready_to_accuse"], "ends": true,
      "title": "Case closed", "when": [{ "case_outcome": "solved" }] }
  ],
  "flags": { "examined_exam_folder": { "about": "Looked inside the folder", "situation": "folder_examined" } }
}
```

- A situation is **reached** the first time every situation in its `after` has been reached and its
  `when` holds (no `when`: at once). It stays reached even if the conditions stop holding. Several
  situations after the same one, with conditions that exclude each other, are branches (`solved`,
  `not_enough` and `wrong_one` are).
- Reaching one is the event `SituationReached` (field `situation`), once:
  `{ "id": "x", "on": "SituationReached", "situation": "folder_examined", "then": [...] }`.
  Anywhere else, the condition `{ "situation": "folder_examined" }` asks whether it has been reached.
- Which situations are reached is saved with the game. A save from before a situation existed catches
  up when it is loaded, without the events, so old saves fire no triggers.
- `ends` marks a situation that ends its quest; `main` the quest the game is about. `title` and
  `about` are for people.
- `flags` says what each flag means (optional). Once it has entries, `--check` reports a flag the
  content uses that isn't listed but looks like a typo of one that is; with `"strictFlags": true`
  every flag the content uses must be listed.
- A flag's `"was"` lists the names it had before: `"heard_alibi": { "about": "...", "was": ["questioned_professor"] }`.
  A save made under an old name carries over to the new one when it is loaded, and `--check` reports
  content that still uses an old name. Renaming a flag in the story view writes it for you.

`--check` reports a situation that can never be reached (and says which `after` or
`when` is to blame), a quest none of whose ends can be reached, an `after` that names no situation or
goes round in a circle, and a trigger that waits for a situation there isn't, for main and side quests
alike; a listed flag nothing uses is a warning. The story report lists every situation, what it waits for and what reacts to it, and
`RPGEngine --story-view` draws them as blocks on a timeline.

#### Editing the story without JSON

Turn on **EDIT** in the story view (`RPGEngine --story-view --edit`, or the **Story** tab of the studio,
`--map-view`). Every change is saved in its file at once, as you would have written it, and **undo**
(Ctrl+Z) takes it back, across every file it touched; a copy of each file goes to `mapview/backup/`
before its first change.

- **+ situation**: its title (the id is made from it), its quest, and what it comes after (the
  selected situation, to start with). It goes into story.json after that one; a game without a
  story.json gets one.
- Select a situation to change its title, quest, *the last part of its quest*, what it is about, what it comes
  after (**x** takes one away; **+ comes after...** lists only those that wouldn't make a circle) and
  **When**, the conditions, picked from lists as in the person window.
- **When it is reached**: **+ do something when it is reached** adds a `SituationReached` trigger to
  triggers.json; its *only if* and *it does* are picked from lists too.
- **+ flag**: its name, what it means, the situation it belongs to and its first use: *set when that
  situation is reached* (added to the trigger waiting for it, or a new one) or *that situation waits
  for it* (added to its `when`). One step, so one undo takes it all back.
- Select a flag to change what it means and the situation it belongs to, or **Rename...** it: every
  NPC, dialogue, trigger, case.json and story.json entry that names it changes in one step, and the
  old name goes into its `"was"`.
- **Take this situation away...** takes it out of story.json and out of the `after` of those that
  waited for it; while a trigger or a condition still names it, it says which and changes nothing.

A file saved in VS Code while the story view is open is read again; a change the story view had
made from the old text is refused rather than written over yours. The build folder's copy of
`Resources/` isn't changed (the next build would overwrite it): run the tools on the game's own folder.

### Looking at something

`Z` in front of a prop is the event `PropExamined`, with the fields `map`, `prop` (its id), `x` and `y`:

```json
{ "id": "study_desk", "on": "PropExamined", "map": "Study", "x": 3, "y": 2,
  "then": [{ "start_dialogue": "desk" }] }
```

`"prop": 89` instead of `x` and `y` means every filing cabinet on that map. Under a big prop the cell in
front of the player often holds an invisible wall, so `x`, `y` is safer there; the map viewer shows them.
If you move or delete what such a trigger waits at in the map editor, its status line says so: change the
trigger's `x` and `y` to the new place.

### Something happens when the player walks into a part of a map

In the map editor (`--map-view MAP --edit`), take the **Zones** tool (key Z) and drag over the cells; type
the zone's name in the Inspector and press Enter. Drag a zone's edges or corners to resize it and its inside
to move it; the Inspector says which triggers wait for it, and renaming it there renames it in them too.
Each change is saved at once and is one step of Ctrl+Z. Or name the area in `Resources/data/zones.json`
yourself (`x`, `y` is its top left cell; the map viewer shows cells and draws the zones). Then use the
event `ZoneEntered`:

```json
{ "id": "back_of_the_class", "map": "Class12F", "x": 0, "y": 2, "w": 3, "h": 3 }
```
```json
{ "id": "ink_on_the_floor", "on": "ZoneEntered", "zone": "back_of_the_class", "once": true,
  "then": [{ "say": "Red drops on the floor." }] }
```

The event comes each time the player walks in from outside, not while they stand there.

### Something happens the first time the player enters a place

```json
{ "id": "first_visit_study", "on": "MapEntered", "map": "Study", "once": true,
  "then": [{ "say": "The study smells of cold pipe smoke." }] }
```

### Somebody who stops the player on sight

`"sightRange": 4, "sightDirection": "Left"` on an NPC (in the editor: **Edit this person...**, *cells they see*). When the
player comes into view they walk up and speak; `"flagOnInteract": "some_flag"` makes it happen once. They don't see past walls,
props, things on the floor or other people. If something blocks their way for two seconds, they speak from where they
are. `--check` warns about somebody who looks straight at a wall and so never sees anyone.

### A shop

The effect `{"shop": [{"itemName": "Axe"}, {"itemName": "Lamp", "quantity": 1}]}`, for example in an NPC's `then`. In `items.json`
each thing needs a `buyPrice` above 0, or the shop doesn't offer it and `--check` warns. TAB turns to the page where the
player sells; it lists what has a `sellPrice`. `shopTexture` is the picture shown (none: an empty box). Buying a thing is an
`ItemObtained` event like finding it; its triggers run when the shop closes.

### A door that needs an item

An NPC (a guard, or a prop-like NPC such as the tree) that disappears once a flag is set:

```json
{
  "id": 142, "texture": "Security1",
  "visibleIf": [{ "not_flag": "archive_open" }],
  "dialogue": [{ "lines": ["The archive is closed.", "Unless you have a key."] }],
  "then": [{ "if": [{ "has_item": "ArchiveKey" }], "then": [{ "set_flag": "archive_open" }] }]
}
```

`ArchiveKey` must exist in `items.json` (`--check` says so if it doesn't).

### A map

1. `Resources/maps/<Name>_ground.csv` (tile ids from `tiles.json`) and `<Name>_props.csv`
   (`-1` for nothing; prop, NPC or item ids). **Both the same size**: pad with `-1`. An item on the
   ground is drawn at the `zIndex` its `items.json` entry gives (0.1 without one: under the player).
2. Doors in `Resources/maps/connections.txt`: `From x y -> To x y`, one line each way (see
   *A door between two maps*).
3. Music in `Resources/data/bgm_mapping.json`. Without an entry the map plays `DEFAULT`.
4. Check: `RPGEngine --check`, then look at it: `RPGEngine --map-image <Name>` (or
   `--map-text <Name>` for a text version).

#### A new room, step by step

1. Pick a name (`Study`) and a size, for example 8 cells wide and 7 high.
2. `Study_ground.csv`: 7 lines of 8 tile ids. Use a floor tile everywhere, and `-1` in the last
   line. That line is where the door goes; the player can't walk on `-1`.
3. `Study_props.csv`: 7 lines of 8 `-1`s. Same size as the ground.
4. Open the viewer on it. Type prop ids from the palette and save; look at each one.
5. Put a `990` in the last line and join the room to another map (next section).
6. Put `999` where the player shouldn't walk (see *Walls around a big prop*).
7. Add the music line.
8. Turn on **screen** in the viewer and point at the cell where the player comes in. What they
   should notice first must be inside the white line.
9. Run `RPGEngine --check`. Then walk through the door in the game, both ways.

#### A door between two maps

The player never stands on the door. They stand **in front of** the `990` and bump into it. So a
warp starts at the walkable cell in front, not at the `990`.

`HallWay12` and `ExamOffice` are joined like this:

```
HallWay12   9 1 -> ExamOffice 8 8
ExamOffice  8 8 -> HallWay12  9 1
```

- In `HallWay12` the `990` is at `9,0`. The player stands below it at `9,1` and walks up.
- They land in `ExamOffice` at `8,8`. The landing cell must be walkable.
- To go back they stand at `8,8` and walk down into the `990` at `8,9`. That is the second line.

Coordinates are `x y`, counted from 0. Write both lines: each is one direction. Landing on the
`990` itself also works (the player steps off it), but the cell in front is simpler.

In the picture a green box is a cell where a warp starts and a green ring is where one lands. A
warp that can't work is red, and the message is at its line in `connections.txt`.

`--check` follows the warps from where a new game begins, through every door the player can walk to. A door
behind a wall (`the player can't walk to Hall 3 4 from where they enter`) is a problem if nothing else leads
where it goes: no other door they can use and no `warp` effect. If something does, it is a warning. The door's
own way back doesn't count, since nobody gets to the other side. It takes every `warp` effect to be
possible, and names the first door in the way: once that is open, the next one may be named.

A game without `connections.txt` has a problem too, unless it has one map and no door (`990`) on it.

#### Something to examine

A prop has no text. To make a thing the player can read or inspect, make it an NPC with a picture
of the thing:

1. Put the image in `Resources/npcs/` as `<Name>_Down.png`. One image is enough.
2. Add an NPC to `npcs.json` with `"texture": "<Name>"` and its `dialogue`. For a 16x16 image, set
   `"visualOffsetY": -16` to centre it in its cell (people are drawn higher), and `"zIndex": 0.9` to
   draw it on top of a table.
3. Place its id in `_props.csv`.

The folders in `ExamOffice` (NPCs 143, 144 and 145, texture `CaseFile`) work this way. An NPC
blocks its cell, so it needs no `999`. It can lie on a table: 143 is in a cell the table covers.
The player must be able to stand next to it: if they can't, `--check` calls it a problem when it does
something (or a trigger waits for it), else a warning. A person can be talked to across a counter, a prop
behind one can't be examined.

#### Seeing the map from VS Code

Build the game first (`cmake --build build -j4`); the tasks use `build/RPGEngine`. When VS Code
asks, trust the folder (tasks don't run otherwise) and install the recommended extensions.

**The viewer window.** Open a map's CSV and click **Map viewer** in the status bar at the bottom
(the button comes from the recommended *Tasks* extension, `actboy168.tasks`; without it, use
*Terminal → Run Task… → `map: open viewer`*). It opens the studio: the **Map** in the middle, with
the **Story** as a second tab, the **Palette** on the left, the **Inspector** on the right, and
**Problems** and **History** below. Drag a tab to put it elsewhere (beside another, or out as its
own window); **View** opens a closed one again and puts them all back (*Reset the layout*). Where
they are is kept for next time. In the **Story** tab, the **map** button before a place shows it on
the map (a person, a zone, a trigger's cell, whoever starts a conversation), outlined in blue. Keep
the window beside VS Code:
- it redraws within a second of saving the CSVs, the data JSONs or an image on the map;
- point at a cell to see its `x, y`, what is there, the warps, and the prop whose art covers it;
  mouse wheel zooms, dragging moves;
- click a cell to keep it pointed at while you type in VS Code; click it again to let go;
- **screen** outlines what the game's screen shows with the player in the cell you point at;
- click a line under **Problems** to go to its cell;
- **History** lists your changes to this map, oldest first; while editing, click one to go back to
  just after it (later ones stay listed, greyed, and can be done again the same way);
- a half-typed cell keeps the last good picture up until the next save;
- clicking the button on another map switches the same window to it.

It runs a copy of the game (`build/viewer/`), so you can rebuild the game while it is open. Close
and reopen it to use the new build.

**Placing props with the mouse.** Tick **EDIT** in the viewer. Every click is saved in the map's
CSVs at once; there is no Save button. Left click uses the tool, middle or right drag moves
the map, the wheel zooms. Each tool has a key (**S** Select, **P** Place, **G** Ground, **W** Walls,
**D** Warp); *Help → Keys* lists every key, and *Help → Show the guide* shows the four cards the
studio shows the first time it opens. The **Palette** has a tab for **People**, **Props**, **Items**
and **Tiles**, each by name (the id beside it, dimmed); click one and then click cells, or drag it
straight onto a cell. Cells with a problem are marked on the map (red for errors, yellow for
warnings, the toolbar's **problems** hides them), and pointing at one says what is wrong.

1. **Ground:** the floor layer (`_ground.csv`). Click a tile in the list and drag over cells to paint
   them; props stay where they are. Tiles marked *blocks* can't be walked on, so they are never
   painted on a warp. **fill the area** makes a click change every joined cell that has the same
   tile. Alt+click takes the tile from the map; *no tile* removes it.
   **A bigger map:** paint outside its edge. A green frame shows the new size; cells you didn't paint have
   no floor (dark red), which *fill the area* can fill. To the left and the top this only works while
   no warp, warp effect, patrol point or start of a new game uses the map's cell numbers, as those would all change; so
   make a map big enough there before connecting it. Undo makes it small again; nothing else does.
2. **Place:** search the list on the left (props, NPCs and items on the ground), click one, click cells. It stays in hand, so ten
   trees are ten clicks; Esc puts it away. It is drawn where the game will draw it, and the green cells
   are the ones it covers but the player could still walk on. It goes only on an empty cell (a solid prop
   may replace a `999`), and a solid one (an NPC is solid) never on a warp. An NPC's id is one person:
   placed where it already stands somewhere, the line at the bottom says where, as it is now in two places.
   With an NPC in hand you can choose **Same person** (that) or **New person like this**: give a name,
   click a cell, and a copy with its own id (the same looks, words and quest flags) is added to
   `npcs.json` and placed there.
   **A new person:** **+ New person...** asks for a name (for you and the editor; the game doesn't show
   it), a picture from `Resources/npcs` (`NAME_Down.png`; `_Up`, `_Left` and `_Right` too for one who walks
   around), the facing, whether they walk around, and what they say. Then click a cell. Their entry in
   `npcs.json` and the cell are one change: one Ctrl+Z takes back both.
   **A look from your own pictures:** **Import pictures...** (in the People tab or the New person form), or
   drop PNG files or a folder on the studio while EDIT is on. Each picture gets a facing (Down, Up, Left,
   Right) and standing or step 2 or 3, guessed from its name (`guard front.png`, `GuardWest.png`,
   `guard_down2.png`); change any that are wrong, give the look a name, and **Import** copies them to
   `Resources/npcs/<Name>_Down.png`, `_Down2.png`... A down picture is needed; a missing facing looks like
   another (right like left, up and left like down) and a facing without steps glides. One Ctrl+Z removes the
   copies. Pictures are 16x24 like the others; other sizes work but are noted.
   **Simple mode** (View > Simple mode, or `--simple`) hides ids, file names and JSON paths everywhere in the
   studio and says each problem in words; `--check` still prints the exact ones.
3. **Walls:** drag over empty cells to write `999`. Start on a wall to remove walls.
4. **Select:** click a prop, NPC or item; click again for the one behind it. **Drag** it to move it, with
   the walls that only it needed (orange) if the box is ticked; it is drawn where it would go, red where it
   can't (same rules as Place), and one Ctrl+Z puts it back. A patrolling NPC's patrol cells are in
   `npcs.json` and don't move with it. **Delete** (or the Delete
   key) removes it, with its own walls if the box is ticked; deleting an NPC from the only place it stands
   says so, as it is then gone from the game. A selected NPC's panel says what they do (looks, moves,
   says, when they appear, what happens after talking), where else they stand, and in yellow what is
   wrong with their entry. **Edit this person...** opens their window: name, picture, facing, how they
   move (standing, wandering, a patrol's cells, looking around), how far they see, **Appears when**,
   **After talking** (the quest flags they set, items they give: pick a kind, then its name from the list,
   or type a new flag), **Says** (lines for each moment, the first whose conditions hold is said; or a
   conversation from `dialogues.json`; lines below some that are always said are marked *never said*) and
   **Looks different when**. Each change is saved in `npcs.json`
   at once, as one Ctrl+Z, and a mistake shows in red under its row in the words `--check` uses.
   **Wall green**
   blocks every green cell at once: right for tables and buildings, wrong for trees and roofs, which
   the player walks behind.
   **story:** in the toolbar shows the map at a moment of the story: tick the flags set by then, and people
   whose *Appears when* doesn't hold are gone, and each wears the look that holds (items and clues count
   as not had). `--map-view MAP --state flag1,flag2 --screenshot FILE` (or `--state start`) saves it.
   **Play from here:** right-click a cell (editing or not) and choose **Play from here**: the game opens
   in a window of its own, starts a new game, sets the flags of the story moment, puts the player on
   that cell and gives you the keyboard. Arriving starts the map's triggers, as walking in does. Its
   saves go to `mapview/play/run/user`, never to your own; the script it ran is in `mapview/play/`
   (`<map>_<x>_<y>.play`) and the game's log in `mapview/play/run.log`. A wall, a solid prop, a
   person who is always there or a door can't be a start; the menu says why. It works for any game,
   also on a folder that takes files from another (`assets-from.txt`).
5. **Many at once:** with Select, drag over the floor (or Shift+drag from anywhere) to select everything
   in a rectangle; the Inspector says how many of what. Drag one of them to move them all, or press the
   arrow keys to move them a cell; **Delete** removes them; **F** shows them as big as fits. **Ctrl+C**
   copies what is selected (one thing or a rectangle, with the walls only they needed), **Ctrl+V** takes
   the copy in hand and a click puts it down with its top-left corner there, in this map or another; red
   means it can't go there, and the tooltip says why (it goes all or not at all, by the rules of Place).
   Each of these is one step for Ctrl+Z. A person put down again is the same person in one more place.
   `--map-view MAP --edit --select X,Y:X,Y --screenshot FILE` saves a rectangle selected.
6. **Where the game starts, its title and menu** (only a game with a `game.json`: see "A new game").
   Right-click a cell and choose **The game starts here**; the cell of a new game's start has a green
   outline and the tag *start*. A wall, a person who is always there or a door can't be it, and the menu
   says why. **Game > Title and menu...** in the menu bar changes the title and whether the start menu has a
   bag and shows money (Enter saves, Esc closes). Each is one step for Ctrl+Z, and nothing else in the file
   changes. If a new game can't start (its map was renamed, a wall stands on its cell), **Problems** says
   so whatever map is open. While `game.json` isn't whole JSON it is left alone, and the maps can still be edited.
   In the Studio, `--map-view` without a map opens the map the game starts on, or brings the editor to the
   front if it is open already.
7. **Undo** (Ctrl+Z), **Redo** (Ctrl+Y) and **Undo all** work until you close the window. Before the
   first change the CSV is copied to `mapview/backup/`; the line at the bottom says where.

Save the CSV in VS Code **before** you click in the viewer: the viewer can't see text you haven't
saved. If the file was changed outside since the viewer read it, your click is not applied and the map
is read again. New items are still typed by hand.

**A new map.** **New map...** asks for a name, a size and a floor tile, makes both CSVs and opens the
map. Then paint it, place props, and connect it: the player gets there only through a warp. Music goes in `bgm_mapping.json`.

**Warps.** With **Warp**, click a door, or the wall or edge cell where a door should be (blue; the
player stands on the green cell and walks into it). Then open the other map from the list on the right
and click the door it leads to. That writes both lines of `connections.txt` and any missing invisible
door (`990`). Untick **both ways** for a warp that only lands somewhere. The list on the right shows this
map's warps, with **Open** and **Remove**. Undo covers the doors, not the warps: use Remove.

**Your own props and tiles.**
1. Copy the PNG into `Resources/props/` (or `Resources/tiles/`; a tile is 16 x 16 pixels).
2. **+ New prop...** (or, with the Ground tool, **+ New tile...**), and choose the picture; unused ones
   come first.
3. For a prop, give a name, say whether it stands up and blocks, and drag the picture to where it
   should be around its cell (orange). The person shows the size.
4. **Add it.** It gets an id from 600 to 899 in `props.json` or `tiles.json` and is in your hand.

**Change this prop...** opens the form again for the ones made this way; the change shows wherever it
is placed. Undo is only for maps: the data files are copied to `mapview/backup/` before their first
change.

**The picture file**, when you would rather stay inside VS Code:

1. Open `Resources/maps/<Name>_props.csv` (or `_ground.csv`).
2. *Terminal → Run Task… →* **`map: preview this map`**. For a shortcut, add this to your own
   `keybindings.json` (*Preferences: Open Keyboard Shortcuts (JSON)*):
   ```json
   { "key": "ctrl+alt+m", "command": "workbench.action.tasks.runTask", "args": "map: preview this map" }
   ```
3. Open `mapview/<Name>.png` beside the CSV. It reloads each time you run the task.
4. Mistakes are listed in the **Problems** panel; click one to jump to the cell.

Other tasks: `map: preview all maps`, `map: palette`, `content: check`.

How to read the picture:

| Mark | Meaning |
| --- | --- |
| red tint | the player can't walk here: the ground, a prop or an item is in the way |
| cyan box | an NPC stands here, and blocks the player too |
| dashed cyan box | an NPC that isn't always on this cell: it appears, walks around or walks up |
| red stripes | an invisible wall (`999`) |
| blue `D` | the invisible door (`990`) |
| gray stripes with a number | another invisible prop, such as `24` |
| green box with `> MAP x,y` / green ring | a warp starts / lands here |
| the same in red | this warp can't work (see the messages) |
| yellow strip | what an NPC with line of sight sees |
| `?` on an NPC | it is there only when its `visibleIf` holds |
| `M` on an NPC | it walks around (wanders or patrols) |
| cyan number | an NPC with `"visible": false`: not drawn, but it still blocks |
| white line | what the game's screen shows (`--camera`, or **screen** in the viewer) |
| red box with a number | an id that doesn't exist |
| solid magenta | an image the game can't draw |

**Choosing an id.** In `mapview/palette.png` the yellow square is the **anchor**: the CSV cell you
type the id into. A big prop is drawn around it (from its centre, plus its `offsetX`/`offsetY`), so
the palette shows which cells it will cover. A red corner means the prop itself blocks its anchor
cell; block the other cells with `999` (next section).

**Walls around a big prop.** Only the cell you typed the id in is solid. For the rest:

1. Place the prop, save, and click any part of it in the viewer.
2. The orange line is every cell its art covers. The orange dot is the cell with the id. **Green
   cells are covered, but the player can walk on them.** The text lists them by CSV row:
   `308 covers 9 cells, 3 of them walkable: y 2: x 7-9`. Row `y 2` is line 3 of the file.
3. Decide for each green cell. Walking behind a tree or under a roof is right: leave it. Walking on
   a table top or through a wall is wrong: type `999` there.
4. Save. The outline stays, and the cells you blocked lose their green.

A rim one pixel wide doesn't count as covering a cell. To type many `999`s at once, use VS Code's
column selection (Shift+Alt+drag).

**Coordinates.** Every picture, message and `connections.txt` uses `x, y` from 0. Messages about a
CSV also give `line, field` from 1, as the editor shows them.

**Don't use Rainbow CSV's *Align* or *Shrink*.** They rewrite every line of the file.

(The map editor writes these files; maps from Tiled stay an option for later.)

## A dark map with lamps, smoke or dust

A map can be lit: dark where nothing shines, bright around its lamps. Say which maps in
`data/display.json`:

```json
"lighting": {
  "ambient": 0.3,
  "color": [0.72, 0.78, 1.0],
  "maps": { "woodB1": {}, "GENERATED_CAVE": { "ambient": 0.2 } }
}
```

(The Finals lights only woodB1, the gang's cellar; the cave line shows a map with its own ambient.)

- `ambient` (0 to 1) is how bright the map is where no lamp shines; `color` tints that light
  (here a cold blue). A map in `maps` can have its own `ambient` and `color`.
- Leave `maps` out and every map is lit. `"mode": "off"` (or no `lighting` at all) turns it off
  and the game looks exactly as without it.
- The light is over the map only: dialogue boxes, menus and screens are never darkened. The
  colour grade comes after it, so a lit map is still noir.

Then give a prop a light in `data/props.json`:

```json
{ "id": 507, "comment": "PROP_LAMP_POST", "textures": ["LampPost.png"], ...,
  "light": { "radius": 3.5, "color": [1.0, 0.86, 0.6], "intensity": 1.1, "flicker": 0.12, "at": [0.3, -1.1] } }
```

- `radius` in cells (0.25 to 32): the light fades smoothly to nothing there.
- `color` [r, g, b] from 0 to 1, `intensity` 0 to 4 (how much it adds at its middle; above 1 the
  middle is fully bright over a wider circle).
- `flicker` 0 to 1: how much it dims now and then, like a flame or a bad bulb (0: steady).
- `at` [x, y] in cells from the middle of the prop's picture, y down: `[0, -1]` is a cell above it
  (a lamp's head). A prop without `textures` can carry a light too: light with no lamp.
- A light shines only on lit maps; the same lamp post on an unlit map looks as before.

Smoke or dust: `"particles": {"kind": "smoke"}` or `{"kind": "dust"}` on a prop, with `rate`
(new ones a second, 0.1 to 60), `area` (cells around the prop they start in) and `color` if the
kind's own aren't right. Smoke rises and spreads; dust drifts about slowly. They show on every
map the prop is on, lit or not, and they move the same way in every scripted run.

`RPGEngine --check` names a wrong field (`props.json: prop 507: light.radius: expected a number
from 0.25 to 32.0, got 0`) and a map in `lighting.maps` that doesn't exist. `--map-image MAP` and
the studio draw lit maps with their lamps (particles move, so they aren't drawn there; a prop
without a picture shows its id). In the game, `tests/play/lights.play` shows woodB1 lit.

## The window: its size, fullscreen and how the picture fills it

The game always draws a 1280x720 picture and scales it into the window, so nothing you make depends on
the player's screen. The player changes the window in **Settings** (from the title page or the start
menu): **Fullscreen**, **Vsync**, and **Picture** (*Fill the window*, or *Sharp pixels*: whole steps
only, with black bars); F11 switches fullscreen too, and a window resized by hand opens at that size
next time. They are kept in the user folder's `settings.json`:

```json
"display": {"fullscreen": false, "vsync": true, "scale": "fit", "width": 0, "height": 0}
```

(`width` and `height` 0: the largest whole multiple of 1280x720 that fits the screen.) To try a size
without changing them, `RPGEngine --window 1920x1080`; with `--script` too, and the dumps are the same
as at 1280x720. The game moves in steps of 1/60 s whatever the screen's refresh rate, so walking speed
and timings don't change on a 144 Hz screen.

## Before you commit

```bash
RPGEngine --check                      # no problems
RPGEngine --story-report | grep -A5 "## Problems"   # nothing unreachable
ctest --test-dir build/tests           # the same checks, plus everything else
```

## A new game

Start `RPGEngineStudio` without anything after it. Its first page has everything to make a game, play it and give it away:

- **New game...** asks what it is called and where its folder goes, makes it and opens it in the editor.
- **Open a folder...** puts a game that is on the computer already in the list.
- Each game in the list has **Edit**, **Play** and **Export...**. **More** shows its folder, or takes it off the list;
  the game itself is never deleted. A game whose `game.json` is damaged says what is wrong, with a button to mend it if
  that can be done.
- **Export...** checks the game first. If something is wrong it says what, in plain words, and offers **Export anyway**
  unless the game can't start at all.

It all works with the keyboard too (Tab, the arrows, Space). Each button is also a command:

`RPGEngineStudio --new FOLDER --title "The Old Library"` makes one: a copy of the starter (`games/starter/`: two
rooms with a door between them, somebody to talk to, a letter to find, a tune, and more people, furniture and floors to place)
with that title and saves of its own. Without `--title` it is called what the folder is. FOLDER is made, or must be
empty, and can't be inside another game; if anything goes wrong, nothing is left behind. Then
`RPGEngineStudio --game FOLDER` plays it, and `RPGEngineStudio --game FOLDER --map-view Room1 --edit` edits it.

The letters on the screen are `Resources/Fonts/text.ttf`, and `Fonts/menu.ttf` for the start menu and the settings if
there is one. For letters the starter's font hasn't got (Chinese, for example) put a font that has them there.

`Resources/CREDITS.txt` says who made the pictures, the tune and the font, and what you may do with them. Keep it with
the game, and add who made what you put in; an export takes it along.

A game needs no code. `Resources/data/game.json` is what it says about itself:

```json
{ "title": "The Old Library", "saves": "the-old-library-3f9a",
  "start": { "map": "Room1", "x": 2, "y": 3 }, "bag": true, "money": false }
```

`saves` names the folder for its saves (a-z, 0-9, `-`): keep it when the title changes, or players lose
their saves. `bag` and `money` say whether the start menu shows them (true if left out). `playerOffsetY` (-9 if left out) is how high the player is
drawn, as `visualOffsetY` for everybody else: 0 for both puts the feet of a picture 24 pixels high just inside
their cell. `games/sample/`
is such a game. `RPGEngineStudio --game FOLDER` plays the one in FOLDER, and takes every tool after it:
`RPGEngineStudio --game games/sample --check`, `--map-view Kitchen --edit`, `--script FILE.play`. Your own
saves while you make it, and the editor's backups, are in the folder's `mapview/`.

To give the game to somebody: `RPGEngineStudio --export FOLDER --to OUT` checks it and makes a folder in
OUT named after the title, with the program, everything the game needs and a `READ ME.txt`. Zip that folder
and send it: it runs without the Studio, on the kind of system it was made on. It never replaces anything
(a second export is `The Old Library 2`). With problems nothing is made, unless you add `--anyway`;
`--simple` says them in plain words. Use a Release build of the Studio: a Debug one makes a large, slow game.
An export that was interrupted can leave a folder `.rpgengine-export-...` in OUT, and a new game that was
interrupted a folder `new-game-...`: you can delete them.

A game with rules, data files or screens of its own needs C++: a `GameDefinition` with them in `SetUp`
and `MakeScreen`, and a `CMakeLists.txt` added to the top one with `add_subdirectory`; `games/lost_property/` is a small example, `games/detective/` a bigger one.
