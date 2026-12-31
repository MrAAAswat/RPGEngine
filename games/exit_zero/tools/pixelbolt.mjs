// The palette, and recipes drawn by Pixelbolt (https://github.com/skulitom/Pixelbolt, MIT).
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
export const OUT = path.join(HERE, '..', 'Resources');
const home = process.env.PIXELBOLT;   // a checkout of Pixelbolt; without it, an installed package
const { renderProject, encodePNG, decodePNG, measureText } =
  await import(home ? pathToFileURL(path.resolve(home, 'src/index.js')).href : 'pixelbolt');

export const C = {
  ink: '#1b1a2e', night: '#26284a', roof: '#313559', roof2: '#3d426b', slate: '#4a5178', steel: '#7680a8', fog: '#a9b3cf',
  pale: '#d5dcea', white: '#f8f6ef', cream: '#efe4cb', sand: '#dccba8', tan: '#b89b72', brown: '#80583f', umber: '#4e3438',
  red: '#e2463f', wine: '#9c2b40', pink: '#f594a4', orange: '#f28c3a', yellow: '#f8d24e', amber: '#d9982b',
  green: '#35a66b', pine: '#1f6b59', lime: '#9ed468', blue: '#3183dc', navy: '#234b96', sky: '#80ccf0', violet: '#7d5cc9', plum: '#4b3686',
  skin: '#f8d0a8', skin2: '#e0a37c', tanned: '#d99a6c', tanned2: '#b3744f', glass: '#b8e2f2', none: 'transparent',
};
const col = c => C[c] ?? c;

// One picture from Pixelbolt operations.
export function draw(w, h, ops) {
  const clean = ops.flat(Infinity).filter(Boolean).map(o => {
    const p = { ...o };
    for (const k of ['color', 'from', 'to']) if (p[k] !== undefined) p[k] = col(p[k]);
    return p;
  });
  const palette = {};
  for (const o of clean) if (o.op === 'grid') {   // each grid brings its own letters
    o.remap = undefined;
    for (const [k, c] of Object.entries(o.keys)) if (o.rows.some(r => r.includes(k))) palette[k] = col(c);
    delete o.keys; delete o.remap;
  }
  return { w, h, data: renderProject({ version: 1, name: 'art', width: w, height: h, palette, frames: [{ name: 'f', ops: clean }] }).frames[0].data };
}
export function save(img, file) {
  const to = path.join(OUT, file);
  fs.mkdirSync(path.dirname(to), { recursive: true });
  fs.writeFileSync(to, encodePNG(img.data, img.w, img.h));
}
export function read(file) { const p = decodePNG(fs.readFileSync(path.join(OUT, file))); return { w: p.width, h: p.height, data: p.data }; }
export function mirror({ w, h, data }) {
  const out = new Uint8ClampedArray(data.length);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) for (let k = 0; k < 4; k++) out[(y * w + x) * 4 + k] = data[(y * w + w - 1 - x) * 4 + k];
  return { w, h, data: out };
}
// Lay b over a, moved by dx, dy.
export function over(a, b, dx = 0, dy = 0) {
  const out = { ...a, data: new Uint8ClampedArray(a.data) };
  for (let y = 0; y < b.h; y++) for (let x = 0; x < b.w; x++) {
    const X = x + dx, Y = y + dy, s = (y * b.w + x) * 4;
    if (X < 0 || Y < 0 || X >= a.w || Y >= a.h || !b.data[s + 3]) continue;
    for (let k = 0; k < 4; k++) out.data[(Y * a.w + X) * 4 + k] = b.data[s + k];
  }
  return out;
}

export const rect = (x, y, w, h, color) => ({ op: 'rect', x, y, w, h, color });
export const box = (x, y, w, h, fill, line = 'ink') => [rect(x, y, w, h, line), w > 2 && h > 2 && rect(x + 1, y + 1, w - 2, h - 2, fill)];
export const oval = (x, y, w, h, color) => ({ op: 'ellipse', x, y, w, h, color });
export const line = (x, y, x2, y2, color) => ({ op: 'line', x, y, x2, y2, color });
export const poly = (points, color) => ({ op: 'polygon', points, color });
export const dot = (color, ...xy) => { const r = []; for (let i = 0; i < xy.length; i += 2) r.push({ op: 'pixel', x: xy[i], y: xy[i + 1], color }); return r; };
export const text = (x, y, words, color) => ({ op: 'text', x, y, text: words, color });
export const middle = (x, w, y, words, color) => { const m = measureText(words); return text(x + Math.floor((w - (m.width ?? m)) / 2), y, words, color); };
export const outline = (color = 'ink') => ({ op: 'outline', color });
export const dither = (x, y, w, h, color, density, more = {}) => ({ op: 'dither', x, y, w, h, color, density, ...more });
