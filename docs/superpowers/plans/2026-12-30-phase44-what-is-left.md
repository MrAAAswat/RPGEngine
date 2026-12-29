# Phase 44: what is left

RPGEngine Studio works: New game, Edit, Play, Export, and mending a damaged game. What wasn't done, or wasn't tried.

## Only a person can try

- Making a small game from nothing with the mouse, on the real window. Tests drove it by keyboard messages and looked at pictures of it.
- How the starter's tune sounds, and its volume.
- Three people who don't program: can they make a game, change a line of talk and send it to a friend, without help?
- An export on a computer that never had the Studio: Windows may warn about a program it doesn't know (it isn't signed).

## Decisions for the owner

- The starter's pictures and tune: under MIT, as the repository's `LICENSE` (now, in the starter's `CREDITS.txt`), or CC0, so that
  nobody has to keep a notice. The notice names "NTUT Open-Source Club".
- When to put the Studio's zip in a release: a `v*` tag uploads only the game's.

## Before anything is public

- `Fonts/micross.ttf` (Microsoft's), the old Pokémon pictures and the music without a known source are still in The Finals. The Studio's
  zip and the games made with it have none of them.
- Licence texts not found yet: mingw-w64's C runtime, the GCC runtime exception, ProggyClean's own, and the Apache 2.0 text.

## Known limits

- The game's folder inside the Studio's zip is called `RPGEngine-<version>-<system>`, as the game's own: unpack the two in different places.
- Words drawn into the map's picture (zone and map names) are ASCII only; emoji aren't drawn.
- Linux builds and runs only in CI; the start screen isn't made bigger on an enlarged Linux screen.
- F saves without saying so; Save in the start menu says it.
