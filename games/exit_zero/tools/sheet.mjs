// Contact sheet: node sheet.mjs OUT.png SCALE FILE...  (to look at what was drawn)
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
const [out, scale, ...files] = process.argv.slice(2);
const home = process.env.PIXELBOLT;
const { decodePNG, encodePNG } = await import(home ? pathToFileURL(path.resolve(home, 'src/index.js')).href : 'pixelbolt');
const k = Number(scale), W = 1200, imgs = files.map(f => decodePNG(fs.readFileSync(f)));
let x = 0, y = 0, row = 0;
const at = imgs.map(i => { if (x + i.width * k > W) { x = 0; y += row + 8; row = 0; } const p = [x, y]; x += i.width * k + 8; row = Math.max(row, i.height * k); return p; });
const H = y + row, data = new Uint8ClampedArray(W * H * 4);
for (let i = 0; i < W * H; i++) data.set([150, 160, 150, 255], i * 4);
imgs.forEach((im, n) => { for (let b = 0; b < im.height * k; b++) for (let a = 0; a < im.width * k; a++) {
  const s = ((b / k | 0) * im.width + (a / k | 0)) * 4; if (im.data[s + 3] > 127) data.set(im.data.subarray(s, s + 4), ((at[n][1] + b) * W + at[n][0] + a) * 4); } });
fs.writeFileSync(out, encodePNG(data, W, H));
