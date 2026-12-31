// The wall and stair kit: walls with thickness on all four sides, stairs that look like stairs, boards and floor stickers that say where they lead.
import { C, draw, save, mirror, rect, box, line, text } from './pixelbolt.mjs';
import { badge, arrow, LINES } from './station.mjs';

const VOID = '#20223f', rgb = c => { const h = C[c] ?? c; return [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16)); };
const RAMP = ['white', 'pale', 'fog', 'steel', 'slate', 'roof2', 'roof', 'night'];
const cut = (img, x, y) => { const d = new Uint8ClampedArray(1024); for (let b = 0; b < 16; b++) d.set(img.data.subarray(((y + b) * img.w + x) * 4, ((y + b) * img.w + x + 16) * 4), b * 64); return { w: 16, h: 16, data: d }; };
// a picture as tiles: Name_00, Name_10 (second column), Name_01 (second row)...
const slice = (name, img) => { for (let y = 0; y < img.h; y += 16) for (let x = 0; x < img.w; x += 16) save(cut(img, x, y), `tiles/${name}_${x / 16}${y / 16}.png`); };

// Where each exit goes: the colour of its board and sticker, its line's letter or its name.
export const TO = { M: ['wine', 'MALL'], P: ['slate', 'PASSAGES'], H: ['orange', 'HALL'], R: ['red', 'LINE'], B: ['blue', 'LINE'], G: ['green', 'LINE'] };

// Rock beside a room: the top of the wall round it, and its outer face where the wall is to the south.
// at(X, Y) says what is at a pixel of the map: 'F' floor, 'W' wall face, 'S' a shaft of stairs going up or down the screen, 'E' one going sideways, '.' rock.
const SIDE = 6, SOUTH = 5, NORTH = 6, FACE = 5;
export function edge(at, X0, Y0) {
  const cap = (X, Y) => {
    if (at(X, Y) !== '.') return false;
    for (const dy of [0, -SOUTH, NORTH]) for (const dx of [0, -SIDE, SIDE]) { const c = at(X + dx, Y + dy); if (c === 'F' || c === 'W' || (c === 'S' && dx && !dy) || (c === 'E' && dy && !dx)) return true; }
    return false;
  };
  const data = new Uint8ClampedArray(1024);
  for (let y = 0; y < 16; y++) for (let x = 0; x < 16; x++) {
    const X = X0 + x, Y = Y0 + y; let c = VOID;
    if (cap(X, Y)) {
      const room = (a, b) => 'FSE'.includes(at(a, b)), out = (a, b) => at(a, b) === '.' && !cap(a, b);
      if (room(X - 1, Y) || room(X + 1, Y) || room(X, Y - 1) || room(X, Y + 1) || out(X - 1, Y) || out(X + 1, Y) || out(X, Y - 1)) c = 'ink';
      else if (out(X, Y + 1)) c = 'steel';
      else if (room(X - 2, Y) || out(X - 2, Y) || room(X, Y - 2) || out(X, Y - 2)) c = 'white';
      else c = room(X + 2, Y) || out(X + 2, Y) ? 'fog' : 'pale';
    } else for (let k = 1; k <= FACE; k++) if (cap(X, Y - k)) {
      const end = !cap(X - 1, Y - k) || !cap(X + 1, Y - k);
      c = k === FACE || end ? 'ink' : k === 2 ? 'orange' : 'steel'; break;
    }
    data.set([...rgb(c), 255], (y * 16 + x) * 4);
  }
  return { w: 16, h: 16, data };
}

export function kitTiles() {
  // Down the screen: treads that catch the light, risers, a rail on each side, and the dark.
  const steps = (dir) => Array.from({ length: 7 }, (_, i) => { const y = dir > 0 ? i * 5 : 27 - i * 5, c = Math.min(i + 1, 7); return [rect(3, y, 26, 5, RAMP[Math.min(c + 2, 7)]), rect(3, y, 26, 3, RAMP[c]), i < 4 && line(3, y + 2, 28, y + 2, i < 2 ? 'amber' : 'brown')]; });
  const rail = (x, y, h) => [rect(x, y, 3, h, 'ink'), rect(x + 1, y, 1, h, 'amber'), rect(x + 1, y, 1, Math.min(h, 14), 'yellow')];
  slice('StairsS', draw(32, 32, [rect(0, 0, 32, 32, VOID), steps(1), rail(0, 0, 30), rail(29, 0, 30), rect(0, 0, 3, 3, 'ink'), rect(29, 0, 3, 3, 'ink'), rect(0, 0, 2, 2, 'yellow'), rect(30, 0, 2, 2, 'yellow')]));
  // Up into a north wall, in a frame that stands out from it.
  slice('StairsN', draw(32, 32, [rect(0, 0, 32, 32, 'night'), steps(-1), rail(3, 6, 26), rail(26, 6, 26), ...[0, 28].map(x => [rect(x, 0, 4, 32, 'ink'), rect(x + 1, 1, 2, 30, 'steel'), rect(x + 1, 1, 1, 30, 'pale')]), rect(0, 0, 32, 5, 'ink'), rect(1, 1, 30, 2, 'steel'), rect(1, 1, 30, 1, 'pale')]));
  // Sideways: each step a little lower than the one before.
  const slope = (y, c) => Array.from({ length: 8 }, (_, i) => rect(28 - i * 4, y + i, 4, 1, i < 5 ? c : i < 7 ? 'amber' : 'brown'));
  const w = draw(32, 32, [rect(0, 0, 32, 32, VOID), ...Array.from({ length: 8 }, (_, i) => { const x = 28 - i * 4, c = Math.min(i + 1, 7);
    return [rect(x, 0, 4, 32, RAMP[Math.min(c + 3, 7)]), rect(x, i + 3, 4, 29 - i, RAMP[Math.min(c + 2, 7)]), rect(x + 1, i + 3, 3, 29 - i, RAMP[c]), i < 5 && rect(x, i + 3, 1, 29 - i, i < 3 ? 'amber' : 'brown')]; }),
    slope(1, 'ink'), slope(2, 'yellow'), slope(3, 'ink'), slope(23, 'ink'), slope(24, 'yellow'), slope(25, 'ink'), rect(29, 0, 3, 5, 'ink'), rect(30, 1, 1, 3, 'yellow'), rect(29, 22, 3, 6, 'ink'), rect(30, 23, 1, 4, 'yellow')]);
  slice('StairsW', w); slice('StairsE', mirror(w));

  // A sticker on the floor before the stairs, and the yellow strip that blind people follow.
  const slab = [rect(0, 0, 32, 32, 'cream'), ...[15, 31].map(k => [line(0, k, 31, k, 'sand'), line(k, 0, k, 31, 'sand')])];
  const strip = (x, y, w, h) => [rect(x, y, w, h, 'yellow'), ...(w > h ? Array.from({ length: w / 4 }, (_, i) => rect(x + 1 + i * 4, y + 1, 2, 2, 'amber')) : Array.from({ length: h / 4 }, (_, i) => rect(x + 1, y + 1 + i * 4, 2, 2, 'amber'))), w > h ? line(x, y + h - 1, x + w - 1, y + h - 1, 'amber') : line(x + w - 1, y, x + w - 1, y + h - 1, 'amber')];
  for (const [n, [c, name]] of Object.entries(TO)) {
    const mark = way => n in LINES && n !== 'Y' ? [text(8, 0, n, 'white'), arrow(17, 1, way)] : [arrow(12, 1, way)], at = (ops, dx, dy) => ops.flat(9).filter(Boolean).map(o => ({ ...o, x: o.x + dx, y: o.y + dy, ...(o.x2 !== undefined && { x2: o.x2 + dx, y2: o.y2 + dy }) }));
    const pad = (x, y, w, h) => [rect(x + 1, y, w - 2, h, c), rect(x, y + 1, w, h - 2, c)];
    slice(`Mat${n}S`, draw(32, 16, [slab, strip(0, 11, 32, 4), pad(3, 0, 26, 10), at(mark('down'), 0, 1)]));
    slice(`Mat${n}N`, draw(32, 16, [slab, strip(0, 1, 32, 4), pad(3, 6, 26, 10), at(mark('up'), 0, 7)]));
    for (const [side, way] of [['W', 'left'], ['E', 'right']]) slice(`Mat${n}${side}`, draw(16, 32, [slab, strip(side === 'W' ? 0 : 12, 0, 4, 32), pad(side === 'W' ? 5 : 1, 9, 10, 14), arrow(side === 'W' ? 6 : 2, 13, way)]));
  }
}

// The lit boards over the stairs: Board<to>_<way>. As wide as the stairs and their walls, never wider: narrow letters.
const BOARD = 44, NARROW = { M: ['1...1', '11.11', '1.1.1', '1...1', '1...1', '1...1', '1...1'], A: ['.1.', '1.1', '1.1', '111', '1.1', '1.1', '1.1'], L: ['1..', '1..', '1..', '1..', '1..', '1..', '111'],
  P: ['11.', '1.1', '1.1', '11.', '1..', '1..', '1..'], S: ['.11', '1..', '1..', '.1.', '..1', '..1', '11.'], G: ['.11', '1..', '1..', '1.1', '1.1', '1.1', '.11'], E: ['111', '1..', '1..', '11.', '1..', '1..', '111'],
  I: ['111', '.1.', '.1.', '.1.', '.1.', '.1.', '111'], N: ['1..1', '11.1', '11.1', '1.11', '1.11', '1..1', '1..1'], H: ['1.1', '1.1', '1.1', '111', '1.1', '1.1', '1.1'] };
const wide = word => [...word].reduce((w, l) => w + NARROW[l][0].length + 1, -1);
const narrow = (x, y, word, color) => [...word].flatMap(l => { const at = x; x += NARROW[l][0].length + 1; return NARROW[l].flatMap((r, b) => [...r].flatMap((c, a) => c === '1' ? [rect(at + a, y + b, 1, 1, color)] : [])); });
export function boards() {
  for (const [n, [c, name]] of Object.entries(TO)) for (const way of ['left', 'right', 'up', 'down']) {
    const letter = n in LINES, w = BOARD, room = letter ? 14 : 2, x = room + Math.floor((w - 11 - room - wide(name)) / 2);
    save(draw(w, 16, [box(0, 0, w, 15, 'night'), rect(1, 1, w - 2, 1, 'roof2'), rect(1, 12, w - 2, 2, c), letter && badge(2, 1, n, c), narrow(x, 3, name, 'white'), arrow(w - 9, 3, way, 'yellow')]), `props/Board${n}_${way}.png`);
  }
}
