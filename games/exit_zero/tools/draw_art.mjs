// Draws every picture of Exit Zero into ../Resources, with Pixelbolt (Node 20 or newer):
//   npm install --no-save pixelbolt@0.27.0 && node games/exit_zero/tools/draw_art.mjs
// or, with a checkout of it:  PIXELBOLT=path/to/Pixelbolt node games/exit_zero/tools/draw_art.mjs
// Change these scripts, not the PNGs. The same script gives the same pictures.
import { people } from './people.mjs';
import { tiles, props, things, ui } from './station.mjs';
import { kitTiles, boards } from './kit.mjs';

people(); tiles(); kitTiles(); props(); boards(); things(); ui();
