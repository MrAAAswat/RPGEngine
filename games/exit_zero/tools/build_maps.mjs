// Builds every map and data file of Exit Zero:  PIXELBOLT=... node games/exit_zero/tools/build_maps.mjs games/exit_zero/Resources
// Run draw_art.mjs first. It writes over the maps: while it is used, change the maps here and not in the editor.
import fs from 'node:fs';
import path from 'node:path';
import { save, read } from './pixelbolt.mjs';
import { edge } from './kit.mjs';
import { items, npcs, dialogues, triggers, zones, story } from './content.mjs';
const R = process.argv[2];
const png = f => { const b = fs.readFileSync(path.join(R, f)); return [b.readUInt32BE(16), b.readUInt32BE(20)]; };
// ---- catalog
// Walls round the maps that use the kit are drawn as they are needed: Edge_<n>.
for (const f of fs.readdirSync(R + '/tiles')) if (/^Edge_/.test(f)) fs.unlinkSync(R + '/tiles/' + f);
const edges = new Map();
const tileNames = fs.readdirSync(R + '/tiles').map(f => f.slice(0, -4)), T = {};
const solid = n => /^(Edge|Rock|Wall|Stairs|Arch|Gravel|Track|Tunnel|Dusk|Road)/.test(n);
const order = n => n.replace(/\d+/g, d => d.padStart(3, '0'));
const tiles = [], addTile = n => { T[n] = 200 + tiles.length; tiles.push({ id: T[n], texture: n + '.png', zIndex: 0.0, yOffset: 0.0, walkable: !solid(n) }); };
tileNames.sort((a, b) => order(a) < order(b) ? -1 : 1).forEach(addTile);
const flatOnWall = /^(Sign|Board|Poster|Shop|Lockers|WallLamp|Ladder$)/, floorFlat = /^Puddle/;
const labels = { R: 'red line', B: 'blue line', G: 'green line', Y: 'hall' };
const words = n => { let m; if ((m = n.match(/^Sign([RBGY])_(\w+)/))) return `Sign, ${labels[m[1]]}, ${m[2]}`; if ((m = n.match(/^(Pillar|Train)([RBGY])/))) return `${m[1]}, ${labels[m[2]]}`; if ((m = n.match(/^(Shop|Poster|Sign|Vending)([A-Z]\w+)/))) return `${m[1]}, ${m[2].toLowerCase()}`; return n.replace(/([a-z])([A-Z])/g, (_, a, b) => a + ' ' + b.toLowerCase()); };
const O = {}, W = {};
const props = [{ id: 990, comment: 'DOOR', textures: [], zIndex: 0.0, dynamicZ: false, walkable: false, offsetX: 0.0, offsetY: 0.0 }, { id: 999, comment: 'WALL', textures: [], zIndex: 0.0, dynamicZ: false, walkable: false, offsetX: 0.0, offsetY: 0.0 }];
fs.readdirSync(R + '/props').map(f => f.slice(0, -4)).filter(n => !/_\d$/.test(n) && !items.some(i => i.texture === n + '.png')).sort().forEach((n, i) => {
  const [w, h] = png(`props/${n}.png`), id = 300 + i, fixed = flatOnWall.test(n) || floorFlat.test(n) || /^Train/.test(n); O[n] = id; W[n] = Math.ceil(w / 16);
  const p = { id, comment: words(n), textures: [n + '.png'], zIndex: fixed ? floorFlat.test(n) ? 0.05 : 0.2 : 0.8, dynamicZ: !fixed, walkable: floorFlat.test(n), offsetX: 48 * (W[n] - 1) / 2, offsetY: 1.5 * (h - 16) };
  if (/^Board/.test(n)) { p.offsetX = 24; p.zIndex = 0.3; W[n] = 1; }   // over the middle of an opening two wide
  if (/^Board.*_up/.test(n)) p.offsetY = 27;   // above the frame of the stairs
  if (n === 'SuitcaseCat') Object.assign(p, { textures: [n + '.png', n + '_2.png'], animMode: 'LOOP', frameDelay: 70 });
  if (/^Train/.test(n)) p.offsetY = 0;
  if (/^Poster|^SignName/.test(n)) p.offsetY = 9;
  if (n === 'WallLamp') p.light = { radius: 4.5, color: [1.0, 0.8, 0.5], intensity: 1.0, flicker: 0.12, at: [0, 0] };
  if (n === 'StreetLamp') p.light = { radius: 4.5, color: [1.0, 0.86, 0.6], intensity: 0.4, flicker: 0.0, at: [0, -1] };
  if (n === 'BigLantern') p.light = { radius: 6.5, color: [1.0, 0.62, 0.4], intensity: 0.5, flicker: 0.08, at: [0, 0] };
  if (n === 'OldFront') p.light = { radius: 5.0, color: [1.0, 0.8, 0.5], intensity: 0.35, flicker: 0.0, at: [0, 2.5] };
  props.push(p);
});
props.push({ id: 24, comment: 'COUNTER (talk across it)', textures: [], zIndex: 0.0, dynamicZ: false, walkable: false, offsetX: 0.0, offsetY: 0.0 });
O.Dust = 300 + props.length; props.push({ id: O.Dust, comment: 'Dust in the air', textures: [], zIndex: 0.0, dynamicZ: false, walkable: true, offsetX: 0.0, offsetY: 0.0, particles: { kind: 'dust', rate: 3, area: 5 } });
O.Steam = O.Dust + 1; props.push({ id: O.Steam, comment: 'Steam from the soup', textures: [], zIndex: 0.0, dynamicZ: false, walkable: false, offsetX: 0.0, offsetY: 0.0, particles: { kind: 'smoke', rate: 4, area: 0.5, color: [0.95, 0.95, 1.0] } });

// ---- maps
const PX = 8, PY = 4;   // rock round every map, so that the screen never shows its edge
const warps = [], built = {}, clash = [];
class M {
  constructor(name, w, h) { Object.assign(this, { name, w, h }); this.shaft = this.grid(null); this.mat = this.grid(null); this.f = this.grid(null); this.wall = this.grid(null); this.g = this.grid(null); this.p = this.grid(-1); this.line = this.grid(null); built[name] = this; }
  grid(v) { return Array.from({ length: this.h }, () => Array(this.w).fill(v)); }
  floor(x, y, w, h, kind, wall) { for (let b = y; b < y + h; b++) for (let a = x; a < x + w; a++) { this.f[b][a] = kind; this.wall[b][a] = wall; } return this; }
  // a way two (or more) wide along points; only where there's nothing yet, unless told
  way(pts, wall, kind = 'Way', width = 2) { for (let i = 0; i + 1 < pts.length; i++) { const [x, y] = pts[i], [X, Y] = pts[i + 1]; for (let b = Math.min(y, Y); b < Math.max(y, Y) + width; b++) for (let a = Math.min(x, X); a < Math.max(x, X) + width; a++) if (!this.f[b][a]) { this.f[b][a] = kind; this.wall[b][a] = wall; } } return this; }
  paint(c, pts) { const mark = (x, y, m) => { const l = this.line[y][x]; this.line[y][x] = l && l[0] === c ? [c, l[1] | m] : l && l[0] !== c ? l : [c, m]; };
    for (let i = 0; i + 1 < pts.length; i++) { let [x, y] = pts[i]; const [X, Y] = pts[i + 1], dx = Math.sign(X - x), dy = Math.sign(Y - y); while (x !== X || y !== Y) { mark(x, y, dx > 0 ? 2 : dx < 0 ? 8 : dy > 0 ? 4 : 1); x += dx; y += dy; mark(x, y, dx > 0 ? 8 : dx < 0 ? 2 : dy > 0 ? 1 : 4); } } return this; }
  tile(x, y, n, w = 1, h = 1) { for (let b = y; b < y + h; b++) for (let a = x; a < x + w; a++) this.g[b][a] = n; return this; }
  finish() {
    if (this.kit) return this.finishKit();
    const F = (x, y) => this.f[y]?.[x], open = (x, y) => F(x, y) || this.g[y]?.[x];
    const kind = this.grid(null);
    for (let y = 0; y < this.h; y++) for (let x = 0; x < this.w; x++) if (!open(x, y)) { if (F(x, y + 1)) kind[y][x] = `Wall${this.wall[y + 1][x]}Lo`; else if (F(x, y + 2) && !open(x, y + 1)) kind[y][x] = `Wall${this.wall[y + 2][x]}Hi`; }
    const rock = (x, y) => x < 0 || y < 0 || x >= this.w || y >= this.h || (!open(x, y) && !kind[y][x]);
    this.ground = this.grid(-1);
    for (let y = 0; y < this.h; y++) for (let x = 0; x < this.w; x++) {
      let n = this.g[y][x] ?? kind[y][x];
      if (!n && F(x, y)) { n = F(x, y); if (n === 'Hall') n = (x + y) % 2 ? 'Hall1' : 'Hall2'; if (n === 'Mall') n = 'Mall1'; if (n === 'Stone') n = (x * 3 + y * 5) % 7 < 3 ? 'Stone2' : 'Stone1'; if (n === 'Way' && this.line[y][x]) n = `Way${this.line[y][x][0]}${this.line[y][x][1]}`; }
      if (!n) n = 'Rock' + ((rock(x, y - 1) ? 0 : 1) | (rock(x + 1, y) ? 0 : 2) | (rock(x, y + 1) ? 0 : 4) | (rock(x - 1, y) ? 0 : 8));
      if (T[n] === undefined) throw Error(this.name + ' no tile ' + n);
      this.ground[y][x] = T[n];
    }
  }
  // with walls that have a thickness, stairs in a frame and shadows
  finishKit() {
    const F = (x, y) => this.f[y]?.[x], g = (x, y) => this.g[y]?.[x], sh = (x, y) => this.shaft[y]?.[x], open = (x, y) => F(x, y) || g(x, y) || sh(x, y);
    const kind = this.grid(null), face = (x, y) => F(x, y) || sh(x, y)?.[0] === 'E';
    for (let y = 0; y < this.h; y++) for (let x = 0; x < this.w; x++) if (!open(x, y)) { if (face(x, y + 1)) kind[y][x] = [this.wall[y + 1][x], 'Lo']; else if (face(x, y + 2) && !open(x, y + 1)) kind[y][x] = [this.wall[y + 2][x], 'Hi']; }
    const what = (x, y) => F(x, y) ? 'F' : kind[y]?.[x] || g(x, y) ? 'W' : sh(x, y) ? sh(x, y)[0] : '.';
    const at = (X, Y) => what(Math.floor(X / 16), Math.floor(Y / 16));
    this.ground = this.grid(-1);
    for (let y = 0; y < this.h; y++) for (let x = 0; x < this.w; x++) {
      let n = this.mat[y][x] ?? g(x, y) ?? sh(x, y)?.[1];
      if (!n && kind[y][x]) { const [k, h] = kind[y][x], hangs = i => F(x + i, y) ? (i < 0 ? 'W' : 'E') : ''; n = `Wall${k}${h}`; const e = hangs(-1) || hangs(1); if (e && T[n + e] !== undefined) n += e; }
      if (!n && F(x, y)) n = ((x + y) % 2 ? 'Hall1' : 'Hall2') + (what(x, y - 1) === 'W' ? 'S' : '');
      if (!n) { const img = edge(at, x * 16, y * 16), key = Buffer.from(img.data).toString('latin1'); n = edges.get(key); if (!n) { n = 'Edge_' + edges.size; edges.set(key, n); save(img, `tiles/${n}.png`); addTile(n); } }
      if (T[n] === undefined) throw Error(this.name + ' no tile ' + n);
      this.ground[y][x] = T[n];
    }
  }
  // the kit's way out: stairs two deep in a frame, a sticker and the yellow strip before them, a board over them. to: M mall, P passages, R G B a line
  out(x, y, side, to) {
    const E = side === 'W' || side === 'E', cells = [0, 1].map(i => E ? [x, y + i] : [x + i, y]), [dx, dy] = { N: [0, -1], S: [0, 1], E: [1, 0], W: [-1, 0] }[side];
    cells.forEach(([a, b], i) => { this.mat[b][a] = E ? `Mat${to}${side}_0${i}` : `Mat${to}${side}_${i}0`; this.p[b + dy][a + dx] = 990;
      for (const k of [1, 2]) { const X = a + dx * k, Y = b + dy * k; this.wall[Y][X] ??= this.wall[y][x];
        if (side === 'N') this.tile(X, Y, `StairsN_${i}${2 - k}`); else this.shaft[Y][X] = [E ? 'E' : 'S', side === 'S' ? `StairsS_${i}${k - 1}` : `Stairs${side}_${side === 'W' ? 2 - k : k - 1}${i}`]; } });
    const way = { N: 'up', S: 'down', E: 'right', W: 'left' }[side], [X, Y] = { N: [x, y - 2], S: [x, y + 3], W: [x - 2, y - 1], E: [x + 1, y - 1] }[side];
    this.put(X, Y, `Board${to}_${way}`);
    return { map: this.name, cells };
  }
  put(x, y, what, solidRest = true) {
    const id = typeof what === 'number' ? what : O[what]; if (id === undefined) throw Error('no prop ' + what);
    const w = typeof what === 'string' ? W[what] ?? 1 : 1;
    for (let i = 0; i < w; i++) { if (this.p[y][x + i] !== -1) clash.push(`${this.name} ${x + i},${y}: ${what} on ${this.p[y][x + i]}`); this.p[y][x + i] = i ? (solidRest ? 999 : -1) : id; }
    return this;
  }
  puts(list) { for (const [x, y, what] of list) this.put(x, y, what); return this; }
  // stairs n wide from a side of the room; (x, y) is the first cell the player stands on
  door(x, y, side, n = 2) { const cells = []; for (let i = 0; i < n; i++) { const [a, b] = side === 'E' || side === 'W' ? [x, y + i] : [x + i, y]; cells.push([a, b]); const [dx, dy] = { N: [0, -1], S: [0, 1], E: [1, 0], W: [-1, 0] }[side];
      this.p[b + dy][a + dx] = 990; if (side === 'N') { this.tile(a, b - 1, 'StairsLo'); this.tile(a, b - 2, 'StairsHi'); } else this.tile(a + dx, b + dy, { S: 'StairsDown', E: 'StairsEast', W: 'StairsWest' }[side]); } return { map: this.name, cells }; }
}
const join = (a, b) => a.cells.forEach((c, i) => { const d = b.cells[Math.min(i, b.cells.length - 1)]; warps.push(`${a.map} ${c[0] + PX} ${c[1] + PY} -> ${b.map} ${d[0] + PX} ${d[1] + PY}`); });
const both = (a, b) => { join(a, b); join(b, a); };

// A platform: a train standing at the top, empty rails below.
function platform(name, line, w = 46) {
  const m = new M(name, w, 20);
  m.floor(4, 7, w - 8, 7, 'Platform', line);
  m.tile(0, 2, 'Tunnel', w, 1).tile(0, 3, 'Gravel', w, 1).tile(0, 4, 'Track', w, 1).tile(0, 5, 'Gravel', w, 1).tile(4, 6, 'EdgeTop', w - 8, 1).tile(4, 14, 'EdgeBottom', w - 8, 1).tile(0, 15, 'Gravel', w, 1).tile(0, 16, 'Track', w, 1).tile(0, 17, 'Gravel', w, 1);
  for (const x of [3, 14, 25]) m.put(x + 1, 4, 'Train' + line, false);
  for (const x of [10, 17, 24, 31, 38]) if (x < w - 5 && !(line === 'R' && x === 38)) m.put(x, 10, 'Pillar' + line);
  return m;
}
// a block standing on a platform, with a wall to hang things on or stairs up in it; (x, y) is its foot
const hut = (m, x, y, w, line) => { m.tile(x, y - 2, 'Rock15', w, 1); if (w > 1) for (let i = 0; i < w; i++) m.tile(x + i, y - 2, i === 0 ? 'Rock9' : i === w - 1 ? 'Rock3' : 'Rock1'); m.tile(x, y - 1, `Wall${line}Hi`, w, 1).tile(x, y, `Wall${line}Lo`, w, 1); for (let a = x; a < x + w; a++) for (let b = y - 2; b <= y; b++) m.f[b][a] = null; };
const red = platform('RedPlatform', 'R', 56), redW = red.door(4, 8, 'W');
hut(red, 36, 9, 5, 'R'); const redE = red.door(37, 10, 'N'); hut(red, 47, 9, 4, 'R'); red.put(36, 4, 'TrainR', false).put(48, 9, 119).put(50, 9, 'PosterNoodles').put(40, 9, 'SignY_up'.slice(0, 0) || 'PosterExit').put(44, 11, 'Bench').put(51, 12, 'Bin');
red.puts([[12, 11, 'Bench'], [19, 11, 'Bench'], [27, 11, 'Bench'], [33, 9, 'VendingRed'], [34, 9, 'VendingBlue'], [8, 11, 'Bin'], [20, 9, 'MapBoard'], [7, 7, 100], [15, 8, 129], [42, 12, 144], [6, 12, 'Plant']]);
const blue = platform('BluePlatform', 'B'), blueW = blue.door(4, 8, 'W'), blueE = blue.door(41, 8, 'E');
blue.puts([[12, 11, 'Bench'], [20, 9, 'MapBoard'], [26, 11, 'Bench'], [8, 9, 'VendingBlue'], [9, 9, 'VendingRed'], [35, 12, 107], [34, 12, 999], [36, 12, 999], [30, 9, 'Bin'], [6, 12, 'Plant'], [39, 12, 'Plant'], [7, 8, 100], [21, 12, 128]]);
const green = platform('GreenPlatform', 'G', 50), greenW = green.door(4, 8, 'W'), greenN = green.door(4, 12, 'W');
green.puts([[12, 11, 'Bench'], [19, 9, 'VendingRed'], [20, 12, 'Bench'], [27, 9, 'MapBoard'], [7, 10, 100], [22, 7, 120], [34, 10, 'Bin'], [6, 13, 'Plant'], [41, 8, 'Cone'], [41, 10, 'Barrier'], [41, 12, 'Cone'], [44, 11, 'Crates'], [45, 8, 403], [44, 9, 'Crates'], [44, 7, 'Crates'], [44, 13, 'Cone']]);

// The hall.
const hall = new M('Concourse', 66, 48); hall.kit = true;
hall.floor(14, 12, 36, 12, 'Hall', 'C').floor(14, 24, 36, 8, 'Hall', 'C').floor(4, 6, 4, 32, 'Hall', 'Y').floor(8, 16, 6, 3, 'Hall', 'Y').floor(4, 35, 17, 4, 'Hall', 'Y').floor(14, 32, 3, 3, 'Hall', 'Y')   // the lockers, open to the hall
  .floor(4, 5, 7, 3, 'Hall', 'Y').floor(11, 6, 2, 1, 'Hall', 'Y').floor(13, 5, 40, 3, 'Hall', 'C').floor(57, 8, 4, 34, 'Hall', 'Y').floor(50, 20, 7, 3, 'Hall', 'Y').floor(50, 34, 7, 3, 'Hall', 'Y').floor(44, 36, 6, 4, 'Hall', 'Y').floor(50, 36, 1, 1, 'Hall', 'Y').floor(61, 28, 2, 2, 'Hall', 'Y');
const hMallN = hall.out(4, 16, 'W', 'M'), hMallS = hall.out(5, 38, 'S', 'M'), hRed = hall.out(31, 31, 'S', 'R'), hPassN = hall.out(58, 8, 'N', 'P'), hGreen = hall.out(58, 41, 'S', 'G'), hPassS = hall.out(45, 39, 'S', 'P');
const hOld = hall.door(37, 5, 'N', 1); hall.tile(37, 3, 'ArchHi').tile(37, 4, 'ArchLo');
hall.puts([[31, 16, 'HallClock'], [27, 21, 'InfoDesk'], [29, 20, 101], [34, 17, 103], [35, 17, 105], [22, 14, 'Bench'], [39, 14, 'Bench'], [20, 17, 'Bench'], [41, 17, 'Bench'], [12, 6, 109], [14, 7, 110],
  [17, 4, 111], [27, 4, 112], [47, 4, 114], [22, 7, 'Crates'], [32, 7, 'Barrier'], [43, 7, 'Cone'], [50, 7, 'Ladder'],
  [20, 11, 134], [21, 11, 999], [42, 11, 133], [43, 11, 999], [31, 11, 136], [32, 11, 999], [16, 11, 'Tickets'], [46, 11, 'Tickets'], [34, 11, 'SignName'], [24, 11, 'PosterSun'], [26, 11, 'PosterIdol'], [38, 11, 'PosterExit'], [40, 11, 'PosterNoodles'],
  [14, 13, 'Plant'], [49, 13, 'Plant'], [14, 22, 'Bin'], [49, 22, 'Plant'], [36, 21, 100], [8, 34, 'LockersA'], [11, 34, 'LockersB'], [12, 35, 'SuitcaseCat'], [9, 37, 'Bench'], [8, 37, 'Umbrella'], [14, 36, 121], [15, 34, 'Bucket'], [16, 35, 'WetFloor'], [17, 35, 'PhotoBooth'], [20, 34, 'VendingBlue'], [19, 38, 'Bins'],
 
  [16, 20, 127], [44, 20, 124], [36, 27, 125], [25, 27, 126], [28, 14, 145], [40, 21, 146], [18, 6, 149], [19, 30, 'Plant'], [46, 30, 'Plant'], [20, 27, 'MapBoard'], [41, 29, 'Bench'],
  [52, 19, 'SignG_right'], [58, 7, 'SignY_up'].slice(0, 0), [5, 4, 'SignMall'].slice(0, 0), [27, 23, 'SignR_down'].slice(0, 0), [59, 20, 'PillarY'], [59, 26, 'PillarY'], [59, 34, 'PillarY'], [6, 12, 'PillarY'], [6, 24, 'PillarY'], [6, 30, 'PillarY'],
  [62, 27, 'PosterSun'], [57, 7, 'SignExit'].slice(0, 0), [52, 33, 'SignG_right'], [46, 35, 'SignB_down'], [57, 12, 'VendingRed'], [57, 14, 'Bin'], [7, 20, 'VendingBlue'], [4, 26, 'Bench'].slice(0, 0), [49, 38, 'Plant'], [44, 39, 'Bin']].filter(a => a.length));
for (let x = 14; x < 50; x++) { const lane = x >= 25 && x <= 39; if (lane ? x % 2 : true) hall.put(x, 24, lane ? 'Gate' : 'Rail'); }
for (const x of [18, 25, 38, 45]) hall.put(x, 19, 'PillarY').put(x, 29, 'PillarR');

// The mall: a grid of streets that isn't quite one.
const mall = new M('Mall', 62, 48);
const st = (x, y, w, h) => mall.floor(x, y, w, h, 'Mall', 'M');
st(4, 5, 45, 3); st(4, 5, 3, 13); st(18, 5, 3, 7); st(32, 5, 3, 25); st(47, 5, 3, 14); st(4, 16, 22, 3); st(32, 16, 18, 3); st(23, 16, 3, 13); st(4, 27, 16, 3); st(4, 27, 3, 15); st(17, 27, 3, 15); st(17, 39, 42, 3); st(32, 27, 13, 3); st(42, 27, 3, 13); st(55, 5, 3, 37); st(47, 5, 11, 3); st(23, 27, 10, 5); st(32, 30, 3, 2); st(20, 27, 3, 3);
st(10, 34, 5, 4); st(7, 35, 3, 2);                 // where Hana plays
const mHallN = mall.door(57, 11, 'E'), mHallS = mall.door(57, 39, 'E'), mBlue = mall.door(24, 41, 'S'), mPass = mall.door(4, 28, 'W');
mall.puts([[33, 17, 'MallClock'], [33, 18, 104], [8, 4, 'ShopBooks'], [12, 4, 'ShopToys'], [22, 4, 'ShopClothes'], [26, 4, 'ShopClosed'], [36, 4, 'ShopBakery'], [40, 4, 'ShopDrugs'], [51, 4, 'ShopClosed'],
  [8, 15, 'ShopClothes'], [12, 15, 'ShopDrugs'], [21, 15, 'ShopClosed'], [36, 15, 'ShopToys'], [40, 15, 'ShopBooks'], [44, 15, 'ShopClosed'], [8, 26, 'ShopBakery'], [12, 26, 'ShopClosed'], [26, 26, 'ShopBooks'], [35, 26, 'ShopDrugs'], [39, 26, 'ShopClothes'], [27, 38, 'ShopClothes'], [31, 38, 'ShopClosed'], [35, 38, 'ShopToys'], [47, 38, 'ShopBakery'], [51, 38, 'ShopBooks'],
  [22, 38, 'NoodleStall'].slice(0, 0), [25, 6, 'Plant'], [14, 7, 'Bin'], [44, 7, 'Bench'], [20, 9, 'PhotoBooth'].slice(0, 0), [18, 11, 'VendingRed'], [19, 11, 139], [6, 12, 'Plant'], [49, 12, 'Plant'], [47, 18, 'Bench'].slice(0, 0), [16, 18, 'Bench'], [25, 22, 'Bin'], [32, 24, 'Plant'], [41, 29, 'Bin'],
  [55, 20, 'VendingBlue'], [55, 21, 'VendingRed'], [57, 28, 'Plant'], [57, 34, 'Bin'], [55, 30, 'Bench'].slice(0, 0),
  [11, 35, 106], [13, 35, 116], [10, 36, 108], [10, 33, 'PosterIdol'], [13, 33, 'PosterNoodles'].slice(0, 0), [12, 33, 'SignB_right'], [14, 37, 'Plant'],
  [19, 34, 128].slice(0, 0), [45, 40, 123], [12, 6, 147], [38, 6, 148], [30, 6, 125].slice(0, 0), [7, 17, 124].slice(0, 0), [19, 36, 100], [48, 13, 100], [22, 38, 'SignB_down'], [24, 26, 'SignB_down'], [56, 38, 'SignY_right'].slice(0, 0), [56, 4, 'SignY_right'], [5, 26, 'SignMall'].slice(0, 0), [17, 26, 137], [18, 26, 999]].filter(a => a.length));
mall.puts([[26, 28, 'NoodleStall'], [28, 27, 122], [26, 27, 999], [27, 27, 999], [29, 27, 999], [30, 27, 999], [26, 29, 'Stool'], [30, 29, 'Stool']]);
// the kiosk: a counter across an alcove
mall.floor(39, 21, 4, 3, 'Mall', 'M').floor(35, 22, 4, 2, 'Mall', 'M').puts([[41, 22, 117], [40, 22, 'Crates'].slice(0, 0), [39, 20, 'PosterSun'], [41, 20, 'PosterIdol'], [42, 21, 'VendingBlue'], [40, 21, 'Crates']].filter(a => a.length));

// The passages: the lines on the floor go somewhere; the ways without one don't.
const pas = new M('Passages', 66, 52);
pas.floor(30, 20, 8, 8, 'Way', 'Y');
const A = [[10, 5], [10, 12], [24, 12], [24, 16], [33, 16], [33, 20]], B = [[54, 5], [54, 16], [44, 16], [44, 23], [38, 23]],
  RL = [[29, 24], [18, 24], [18, 30], [8, 30], [8, 44]], BL = [[33, 28], [33, 32], [22, 32], [22, 38], [36, 38], [36, 44]], GL = [[38, 26], [50, 26], [50, 34], [42, 34], [42, 40], [60, 40]];
pas.way(A, 'Y').way(B, 'Y').way(RL, 'R').way(BL, 'B').way(GL, 'G');
pas.way([[4, 18], [14, 18], [14, 24], [18, 24]], 'Y').way([[4, 12], [10, 12]], 'Y').way([[4, 12], [4, 18]], 'Y')     // to the mall
  .way([[22, 38], [14, 38], [14, 44]], 'B').way([[54, 16], [60, 16], [60, 30], [50, 30]], 'G').way([[24, 12], [40, 12], [40, 6]], 'Y').way([[18, 12], [18, 6], [26, 6]], 'Y')
  .way([[18, 30], [18, 34]], 'R').way([[36, 38], [36, 34]], 'B').way([[50, 34], [56, 34]], 'G').way([[8, 38], [4, 38], [4, 46]], 'R').way([[46, 40], [46, 46], [54, 46]], 'G').way([[44, 16], [44, 10], [48, 10]], 'Y').way([[24, 24], [24, 20], [20, 20]], 'R').way([[8, 38], [14, 38]], 'R');
const pHallN = pas.door(54, 5, 'N'), pHallA = pas.door(10, 5, 'N'), pRed = pas.door(8, 45, 'S'), pBlue = pas.door(36, 45, 'S'), pGreen = pas.door(61, 40, 'E'), pMall = pas.door(4, 18, 'W');
pas.paint('R', [[31, 24], [18, 24], [18, 30], [8, 30], [8, 45]]).paint('B', [[33, 25], [33, 32], [22, 32], [22, 38], [36, 38], [36, 45]]).paint('G', [[36, 26], [50, 26], [50, 34], [42, 34], [42, 40], [61, 40]])
  .paint('Y', [[34, 22], [34, 16], [24, 16], [24, 12], [10, 12], [10, 5]]).paint('Y', [[36, 23], [44, 23], [44, 16], [54, 16], [54, 5]]);
pas.puts([[31, 21, 102], [30, 21, 'Ladder'], [37, 21, 100], [30, 27, 'Plant'], [37, 27, 'Plant'], [31, 19, 138], [32, 19, 999], [35, 19, 'SignY_up'], [26, 23, 'SignR_left'], [40, 25, 'SignG_right'].slice(0, 0), [46, 25, 'SignG_right'], [26, 31, 'SignB_left'], [28, 37, 'SignB_right'], [12, 29, 'SignR_left'], [52, 39, 'SignG_right'], [46, 15, 'SignY_right'], [14, 11, 'SignY_left'], [6, 17, 'SignMall'],
  [27, 7, 118], [40, 6, 'Barrier'], [40, 5, 'PosterExit'], [19, 35, 'Crates'].slice(0, 0), [18, 35, 'Barrier'], [36, 33, 135], [37, 33, 999], [57, 35, 'Cone'], [57, 34, 'Crates'].slice(0, 0), [4, 46, 'Crates'], [14, 45, 'Crates'], [54, 46, 'Bin'], [55, 47, 'Cone'], [49, 10, 'Bin'], [48, 9, 'PosterNoodles'], [20, 20, 'Cone'], [22, 19, 'PosterIdol'],
  [21, 13, 124].slice(0, 0), [61, 24, 'VendingRed'], [28, 11, 'PosterSun'], [34, 11, 'PosterNoodles'], [58, 15, 'PosterSun'], [16, 37, 'PosterIdol'], [47, 33, 'PosterExit'], [23, 6, 'PosterSun'].slice(0, 0), [35, 11, 'PosterIdol'].slice(0, 0)].filter(a => a.length));

// Behind the third shutter.
const old = new M('OldPassage', 48, 34);
const oldWay = pts => old.way(pts, 'O', 'OldFloor');
oldWay([[24, 28], [24, 22], [12, 22], [12, 12], [22, 12], [22, 6], [38, 6]]); oldWay([[24, 22], [36, 22], [36, 14], [30, 14]]); oldWay([[12, 16], [4, 16], [4, 8]]); oldWay([[12, 22], [6, 22], [6, 28], [14, 28]]); oldWay([[22, 6], [12, 6]]); oldWay([[36, 18], [42, 18], [42, 26]]);
const oHall = old.door(24, 29, 'S'), oPlaza = old.door(39, 6, 'E');
old.puts([[24, 21, 'WallLamp'], [18, 21, 'WallLamp'], [12, 11, 'WallLamp'].slice(0, 0), [15, 11, 'WallLamp'], [22, 5, 'WallLamp'].slice(0, 0), [26, 5, 'WallLamp'], [32, 5, 'WallLamp'], [38, 5, 'WallLamp'], [21, 21, 130], [18, 11, 131], [29, 5, 132], [30, 15, 'Crates'], [4, 8, 'Crates'], [15, 28, 'Barrier'].slice(0, 0), [14, 29, 'Crates'], [12, 7, 'Cone'], [43, 27, 'Cone'], [25, 25, 'Dust'], [13, 18, 'Dust'], [27, 7, 'Dust'], [34, 7, 'Dust'], [37, 20, 'Dust'], [20, 5, 'PosterSun'], [10, 21, 'PosterNoodles'], [33, 21, 'PosterIdol']].filter(a => a.length));

// Exit 0.
const plaza = new M('Plaza', 32, 24);
plaza.floor(1, 8, 30, 12, 'Stone', 'O'); plaza.tile(0, 0, 'Dusk', 32, 8);
for (let y = 8; y < 20; y++) for (const x of [1, 2, 3, 28, 29, 30]) plaza.f[y][x] = 'Grass';
plaza.tile(0, 8, 'Dusk', 1, 12).tile(31, 8, 'Dusk', 1, 12).tile(0, 20, 'Kerb', 32, 1).tile(0, 21, 'Road', 32, 3);
plaza.puts([[10, 7, 'OldFront'], [2, 11, 'Tree'], [27, 11, 'Tree'], [1, 17, 'Tree'], [28, 17, 'Tree'], [20, 11, 'BigLantern'], [19, 12, 115], [7, 12, 'StreetLamp'], [24, 15, 'StreetLamp'], [6, 14, 'Bench'], [22, 16, 'Bench'], [11, 13, 140], [9, 14, 141], [10, 15, 142], [17, 14, 143], [14, 15, 'Puddle'].slice(0, 0), [25, 10, 'Plant'], [6, 10, 'Plant'], [15, 18, 'Puddle']].filter(a => a.length));
for (let x = 4; x < 28; x += 2) plaza.put(x, 19, 'Hedge');
for (const x of [1, 3, 28, 30]) if (plaza.p[19][x] === -1) plaza.put(x, 19, 999); for (const x of [2, 29]) if (plaza.p[19][x] === -1) plaza.put(x, 19, 999);
plaza.p[7][15] = 990; plaza.p[7][14] = 990;
for (const x of [5, 6, 7, 8, 9]) plaza.p[7][x] = -1;
const pzOld = { map: 'Plaza', cells: [[14, 8], [15, 8]] };

both(redW, hRed); both(redE, pRed); both(blueW, mBlue); both(blueE, pBlue); both(greenW, pGreen); both(greenN, hGreen); both(hMallN, mHallN); both(hMallS, mHallS); both(hPassN, pHallN); both(hPassS, pHallA); both(mPass, pMall);
both(hOld, oHall); join(oPlaza, pzOld); join(pzOld, oPlaza);

// the third shutter stands in the arch: the door is only there to be walked into once it's gone
hall.p[4][37] = 990; hall.p[5][37] = 113;
const finished = Object.values(built);
hall.p[21][29] = 24; mall.p[28][28] = 24;
const pad = (g, f) => { const rows = g.map(r => [...Array(PX).fill(f ?? r[0]), ...r, ...Array(PX).fill(f ?? r.at(-1))]); return [...Array.from({ length: PY }, () => f === undefined ? [...rows[0]] : Array(rows[0].length).fill(f)), ...rows, ...Array.from({ length: PY }, () => f === undefined ? [...rows.at(-1)] : Array(rows[0].length).fill(f))]; };
for (const z of zones) { z.x += PX; z.y += PY; }
for (const m of finished) { m.finish(); m.ground = pad(m.ground); m.p = pad(m.p, -1); const csv = g => g.map(r => r.join(',')).join('\n') + '\n'; fs.writeFileSync(`${R}/maps/${m.name}_ground.csv`, csv(m.ground)); fs.writeFileSync(`${R}/maps/${m.name}_props.csv`, csv(m.p)); }
// What hangs on a wall or leads through it mustn't stick out over the rock beside it (more than a wall's own thickness).
const nameOf = new Map(tiles.map(t => [t.id, t.texture])), offRock = [];
for (const m of finished) m.p.forEach((r, y) => r.forEach((id, x) => {
  const p = props.find(q => q.id === id), n = npcs.find(q => q.id === id), pic = p?.textures[0] ? 'props/' + p.textures[0] : n && /^(Shutter|TapedPoster|NoticeBoard|ExitStairs)$/.test(n.texture) ? `npcs/${n.texture}_Down.png` : null;
  if (!pic || (p && !flatOnWall.test(p.textures[0].slice(0, -4)))) return;
  const img = read(pic), mid = x * 16 + 8 + (p?.offsetX ?? 0) / 3; let a = img.w, b = 0;   // the columns with something in them
  for (let i = 0; i < img.w * img.h; i++) if (img.data[i * 4 + 3]) { a = Math.min(a, i % img.w); b = Math.max(b, i % img.w + 1); }
  const rock = X => /^(Rock|Edge_)/.test(nameOf.get(m.ground[y][Math.floor(X / 16)]) ?? 'Rock'), from = mid - img.w / 2 + a, to = mid - img.w / 2 + b;
  let over = 0; for (let X = from; X < to; X++) if (rock(X)) over++;
  if (over > 6 && !/_down/.test(pic) && over < to - from) offRock.push(`${m.name} ${x},${y}: ${pic} is ${over} pixels over the rock`);
  if (/^props\/Board/.test(pic) && to - from > 44) offRock.push(`${m.name} ${x},${y}: ${pic} is wider than its opening`);
}));
if (offRock.length) { console.error(offRock.join('\n')); process.exitCode = 1; }
fs.writeFileSync(R + '/maps/connections.txt', warps.join('\n') + '\n');
// ---- data
const row = o => '    ' + JSON.stringify(o).replace(/":/g, '": ').replace(/,"/g, ', "');
const list = (k, a) => `{ "${k}": [\n${a.map(row).join(',\n')}\n] }\n`;
const pretty = o => JSON.stringify(o, null, 2) + '\n';
const w = (f, t) => fs.writeFileSync(`${R}/data/${f}.json`, t);
w('tiles', list('tiles', tiles)); w('props', list('props', props)); w('items', list('items', items)); w('npcs', pretty({ npcs })); w('dialogues', pretty({ dialogues })); w('triggers', pretty({ triggers })); w('zones', list('zones', zones)); w('story', pretty(story));
w('game', pretty({ title: 'Exit Zero', saves: 'exit-zero', start: { map: 'RedPlatform', x: 26 + PX, y: 9 + PY }, bag: true, money: false, playerOffsetY: 0 }));
w('display', pretty({ colorGrade: { mode: 'none' }, lighting: { ambient: 0.42, color: [0.78, 0.76, 1.0], maps: { OldPassage: {}, Plaza: { ambient: 0.66, color: [0.9, 0.82, 1.0] } } } }));
const tune = n => `/audio/bgm/${n}.wav`; w('bgm_mapping', pretty({ DEFAULT: tune('Passages'), Concourse: tune('Concourse'), RedPlatform: tune('Passages'), BluePlatform: tune('Passages'), GreenPlatform: tune('Passages'), Passages: tune('Passages'), Mall: tune('Mall'), OldPassage: tune('ExitZero'), Plaza: tune('ExitZero') }));
if (clash.length) console.log('CLASH\n' + clash.join('\n'));
