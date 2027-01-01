# Phase 45: endings, and choices you can follow

**Why:** a game made in the Studio can't end. Nothing leads back to the title without C++, so Exit Zero just runs out of things to do. Choices with consequences already work with flags, but a beginner can't make a first conversation, and the Studio doesn't show what a choice changes later.

**Done when** somebody who never saw JSON can take the starter game and make a good ending (bring the letter to the old man) and a bad one (burn it), and look at both pages, all with the mouse. Step 12 drives the same forms one after another without a window; whether a beginner finds them needs a person.

## What the creator gets

**Endings...** (in the Story panel, and **Game > Endings...**, which opens it there; games with a `game.json`) lists the game's endings. Each has:
- a title and pages. A page has words, and can have *only if...* with words for *otherwise*, so both sides of a choice get a line.
- **Then:** *the game is over* (back to the title) or *the player goes on*, with *only the first time* (on at first).
- **It happens when the player...** talks to somebody / picks an answer in a conversation / walks into a zone / comes to a map / gets an item / reaches a moment of the story. Each can have one *and only if*: has an item, doesn't have it, picked a remembered choice, didn't pick it. An answer has none here: it already has its own *offered only if* in the conversation, and the form links to it. For a person who has a conversation, *talks to* says "after any answer" and points to *picks an answer*; if that conversation can warp, it also says the ending won't come after a warp.
- **Where it happens:** every place that leads to it, with *show*, and *x* on those the form can take away. None yet: "Nothing leads here yet."
- **Look at the page:** starts the game on that page, with a tick for each flag or item its pages ask about.

**In a conversation:** each answer has *remember this choice* and, under it, *Later:* with everyone who asks about it. Asked again and answered differently, the last answer counts. **Let the player choose...** in the person window makes the first conversation.

**Plain words** beside the real name for the steps and conditions an ending or a choice needs: ending, flag, not_flag, has_item, set_flag, give_item, take_item, say. Simple mode shows only the plain words. Other kinds keep their real name for now.

## How it is written

- `story.json`: `"endings": [{ "id": "too_late", "title": "Too late", "goOn": true, "once": true, "pages": [{ "if": [{"flag": "picked_burn_it"}], "lines": ["..."], "else": ["..."] }, { "lines": ["..."] }] }]`
- The effect `{"ending": "too_late"}`, usable wherever effects are. Without `goOn` the game is over. `once` needs `goOn`: shown the first time only.
- A remembered choice is an ordinary `set_flag` (`picked_...`), listed with its meaning in story.json's `flags`, so `strictFlags` is content. Its name is kept more than two letters away from any unlisted flag, or the check would call that one a typo.
- Remembered answers of one question exclude each other: each one's `then` also clears the others' flags (`clear_flag`). The Studio keeps that up when a tick is set or taken off.
- Saves: the story's section gets `shown`, the `once` endings already seen, left out while there are none. Old saves load as before.
- A remembered choice's entry also says `"choice": true`: it's meant to be missed. Without it `--check` warns twice for every either-or choice, "can be missed for good" (tried on a small game: it does so today).
- The Studio makes a missing `story.json` with an empty `situations` list, which the loader requires.

## Rules

1. **The effect only asks.** The conversation it stands in goes on to its last words, and a `say` or `warp` beside it happens first. The page opens in the first overworld step in which the player stands and `ProcessEvents` has done its rounds (at most 8), before I and F are read. So no save can fall between asking and the page.
2. It doesn't wait for somebody walking up. *Goes on* freezes them as any screen does; a game over clears the map, which ends a walk-up safely.
3. **Several asked for at once:** every *goes on* page is shown, in the order asked, each once; then the first game over. They open as one screen, so the map doesn't flash between them.
4. Which pages are shown is decided when the screen opens. What an earlier step took is gone by then; the form says so beside item conditions. If no page has anything to say, the title is shown alone.
5. A page that doesn't fit goes on to the next one, split between wrapped rows.
6. A *goes on* page shows every time the effect runs, or with `once` the first time only, wherever it is asked for. It counts as seen when the page opens.
7. **A load doesn't fire a trigger that itself asks for an ending.** Loading sends `MapEntered` again (`Map.cpp:410`). Events of the load are marked, and a trigger that has an `ending` in its own steps isn't fired by them at all: no flag, no "once" used. It works at the next arrival. An ending further down the chain, such as in a conversation the map starts, counts as usual: with a repeating trigger it comes at every load there, which CONTENT.md says. Also: a moment that an older save had already reached when the ending was added sets nothing off, as for any trigger. The form says: "try it from a new game".
8. An ending saves nothing. The form says: "A player who hasn't saved starts again."
9. `ends` on a situation keeps its meaning, reworded in the Studio: "the last part of its quest (doesn't end the game)".
10. The Finals keeps its accusation screen. Old games and saves behave as before.

## Steps

One commit each. Each has its tests first, and its own part of `CLAUDE.md` and `CONTENT.md` in the same commit.

**1. Engine: endings and the effect.**
- `Story` reads `endings` (their ids too, before `ReadIds` returns early) and picks the pages. Every wrong value is named by file and field (`WrongTypesTest`).
- `RegisterEndingRules` adds the effect, its name list and its description (topic `ending`, sets). `ActionScreen::ShowEnding` is added to App, `NoScreen`, `SearchScreen` and the tests' `RecordingScreen`. The schemas are made again.
- Tests: `EndingTest` (parsing, pages, otherwise, nothing to say, several at once in both orders, a long page split).

**2. Engine: the page.**
- `EndingScreen` is an engine `GameScreen` on `PaperPage.png`, not in `open_screen`'s list. App keeps what was asked for, opens it at the end of `ProcessEvents` (past its early returns), and forgets it on title and load. A load's events are marked (rule 7).
- Play scripts see `screen.name`, `title`, `lines`, `page` and `over` (true on every page of an ending that ends the game). `settle` presses Z through pages that go on, and is done when a page that ends the game is up. A `talk` or `warp` after that fails and names the ending.
- Play scripts in `tests/play/behaviour/`: over; goes on; after a conversation's last words; with a trigger, a `say` and a `warp` beside it; F pressed from the last words to the page; asked for as somebody starts to walk up; a *goes on* page and a game over reached together; a `once` page asked for again, also after saving and loading; and the load: get the letter on the map, save, load, no page, leave, come back, page.

**3. Search, index and `--check`.**
- **The story search takes an ending as `say`: play goes on.** `ending` joins `say` and `shop` in both places of `Order::Effs` (`StorySearch.cpp:366` and `:399`), or the quick search would turn itself off. So it costs no extra moves and changes no result of today. When a game has a game over, `--check` says in a `note:` line that it played on after it: what an ending cuts off isn't noticed, and a warning may be about something that no longer matters there. Teaching the search about endings would be the hardest piece of the phase, for a warning few games need.
- A flag with `"choice": true` is never reported as missed for good. `Story` accepts the field (`Story.cpp:245`), and so does the schema.
- `StoryIndex` reads the pages' conditions, and `StoryRef` learns `ending`, or renaming a flag a page asks about would be refused. A page's question about an item counts neither as waiting for it nor as needing it sold.
- `--check`: an ending nothing names, or whose pages can all stay silent, is a warning; one that is named but can't be reached (`StoryReach`) is a problem. In plain words too.
- Tests: an either-or choice, remembered: no warnings; a real lockout beside it is still found; a flag renamed inside a page; a page that asks about an item on sale; the quick search still on in a game with endings; The Finals and Lost Property give the same results as before.

**4. Story scripts.**
- *Play this situation* works for a moment that itself ends the game: the script stops with the page up. A way that needs a game over before its last step fails there and names the ending. The search doesn't look for another way (it already leaves out steps a way doesn't need). Scripts compare the story's `reached`, not `shown`.
- `answer` and `wait_until` also press Z through pages that go on. Otherwise a page that opens while somebody walks up would leave them waiting.
- Tests: a script to a moment that ends the game, one that needs a game over on the way, one past a `once` page, and one with a page opening during a walk-up.

**5. Studio: a rule set that keeps up.** The viewer's is made once today (`MapViewer.cpp:67`). It is made again when story, dialogue or item files change, and so is what points into it (the panel, the context, the story moment). Without this the person window doesn't offer a new ending or conversation. It has file stamps of its own, and making it again clears what the person window (its problems) and the map panel (its flags) keep.
- While any of these files can't be read, the old rule set stays. The Story panel gets the same rule: today it keeps the old story only in one case, which a story.json without situations never meets.
- The Story panel stops saying "no story.json" when there is one without situations.
- Tests: an ending made in the Story panel is in the person window's next list and its "no such ending" goes away; an endings-only story.json and a dialogues.json, each half typed.

**6. Studio: `EndingEditor`** (pure; makes a `StoryEditor::Edit`, as the other story forms do, one undo step each): add, change, remove (refused while something leads to it, saying what), add a place, take a place away.
- *Talks to* goes into that person's `then`: endings with a condition before one without, all before other steps, so a step that takes the letter can't spoil the condition. *Picks an answer* goes into that answer's `then`; the answer's own `if` is never touched. The other four make a trigger.
- It takes away what has the shape it makes, by hand or not: the step alone, or in an `if` that does nothing else. For anything else the form says where to go.
- Tests: other bytes kept, undo, order of steps, every place added and taken away again gives the file back, also from an empty list and from a `then` written as one object.
- If several endings stand on one person, the list shows them in the order they are asked, and they can be moved.

**7. Studio: the endings view.**
- It is a view of the Story panel, beside its situations and conversations, not a window over it: the map stays usable for *show*, and so do undo and redo. Only *new ending* is a small form. So endings, answers and remembered choices share one undo. Opening it turns the panel's EDIT on; a build copy is refused as today.
- *Show*: a person, zone or map on the map; an answer in its conversation; an item or a moment selected in the Story panel.
- The situation's tick is reworded.
- The tests need to click in lists, which no panel test does today: a helper that clicks an item by its label comes with this step.

**8. Studio: *Look at the page*.**
- It writes a script, as *Play from here* does: new game, `settle`, one `do` that sets what is ticked, clears what isn't and asks for the ending, then `play`. What is said because of the ticks comes before the page; the view says so. Conditions it can't tick are named.
- If the game is already over as it starts, `settle` ends with that page up and the `do` fails, naming the ending. The view's button says beforehand when a trigger on the start map asks for a game over.
- Tests: the script it writes, and a kept script with checks (a tick, and a *goes on* page in the way) that CI runs, as `from_here.play` is.

**9. Studio: a first conversation.**
- *Let the player choose...*: only for a person with one always-said entry; otherwise it is off and says why. It makes one node with the person's lines, two answers ("Yes.", "No.") and a node with a line for each, named after the person, then opens it.
- It changes the person, so it is a step of the map window's history. As today, a later change to the same file in the other panel ends that step. The map window already says so; the Story panel, silent today, will too. Test: a change in each, one after the other, both ways round.
- Lines below an always-said entry get a note: "never said: the lines above always are". Today a beginner's new lines land there without a word.
- Tests: `DialogueEditorTest`, `MapEditPanelTest`.

**10. Studio: remembered choices.**
- *Remember this choice*: off with no flag, on with the flags its own `then` sets. If a later node sets it, it says where instead, looking along `goto` only as far as the next question. Flags that every answer of the question sets aren't about the choice and aren't counted. With several left, each has its own tick. Taking the tick off is refused while something asks, naming who. *Picked a remembered choice* lists flags with the mark first, then the others (Exit Zero's have none).
- `StoryEditor::SetFlag` keeps every field it doesn't change. Today it would drop the mark when the meaning is edited. Test for that.
- *Later:* lists direct readers only, and says so.
- Tests: answering twice, differently, leaves one of the two; `StoryPanelTest`; and Exit Zero's choices read correctly (`arrows_hung`, `told_shen`, `ide_invited`).

**11. Studio: the plain words** listed above, in `KindInfo` and `RuleFormWidget`. A kind without them shows its real name.

**12. The beginner's two endings, for real.** A test makes both by driving the person window and the Story panel's forms, as their own tests do, on a copy of the starter, with the burn choice remembered and a "Not yet" answer that ends nothing. It compares the result with `tests/play/endings/` (only its data and maps; the pictures come from the starter through `assets-from.txt`). The Studio's `--check` there must give no problems and no warnings, and two scripts play to each page and back to the title. `ci.yml` runs them.

**13. Exit Zero ends.** Lin's "Noodles?" gets "Noodles." (the ending) and "In a minute." One ending, whose pages say what became of Gu, Shen and Tao, and Mr. Ide, either way. Written in `tools/content.mjs`, since the maps script writes over the JSON. Its two play scripts, which choose opposite things, each check the words they get.

**14. The whole check.** All tests, every play script, `--check` on all five games, old dumps compared `SAME`, no new warnings, `README.md` and the roadmap. Screenshots of each form, looked at.

## Left out, on purpose

Trust points and scores (numbers are a later phase), pictures on pages, a list of endings found, "she will remember that", autosave, and *Play to it* (playing by itself to just before an ending). Making triggers that do anything else, plain words for every other kind, and a story search that knows what an ending cuts off stay for later. So does this: an item or a moment that only one side of a choice gives still gets the "missed for good" warning, which names the answer that closes it.

## Where the three disagreed

- **Effect or story moment?** Effect. A moment is reached once, so a bad ending would stay silent the second time. A moment can still set one off.
- **Once or every time?** Every time, with *only the first time* for endings after which the player goes on.
- **How much form?** It adds, lists and takes away places. Turning every hand-written rule back into one sentence was the biggest piece, and its own author withdrew it.

## Risks

- `--check` won't notice that an ending comes too early and cuts something off. It says that it doesn't look.
- No beginner has tried it. Only a person can judge the form and how the page feels.

Work happens on a local branch `phase45/endings` from `game/exit-zero`. Nothing is pushed or merged, and the uncommitted `wood_props.csv` is left alone.
