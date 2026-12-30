# The starter

The game every new one is a copy of (`RPGEngineStudio --new FOLDER`): two rooms, a door between them, somebody to
talk to, a letter to find and a tune. The build puts `Resources/` in `starter/` beside the Studio. Nothing here may
come from The Finals, and `--check` must find neither problems nor warnings.

- **Pictures and the tune** are Lost Property's (`games/lost_property`), which this repository's own script draws.
  `tools/draw_art.py` copies them in warm colours under plain names. Change that script, not the PNGs.
- **The font** (`Resources/Fonts/text.ttf`) is Atkinson Hyperlegible, Copyright 2020 Braille Institute of America, under
  the SIL Open Font License 1.1 (`Resources/Fonts/OFL.txt`), from https://github.com/google/fonts. A game's own
  `Fonts/text.ttf` is used for everything, unless there is a `Fonts/menu.ttf` for the start menu and the settings.
- **`Resources/CREDITS.txt`** goes with every new game and every export: who made the pictures, the tune and the font, their
  licences (the pictures and the tune are under this repository's `LICENSE`), and what an author may do. Keep it true when
  something here changes.
- `starter.play` walks through all of it and draws every screen.
