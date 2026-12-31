// The station: floors, walls, trains, shops, signs and the things people carry.
import { draw, save, read, over, mirror, rect, box, oval, line, poly, dot, text, middle, outline, dither } from './pixelbolt.mjs';

export const LINES = { R: ['red', 'wine', 'pink'], B: ['blue', 'navy', 'sky'], G: ['green', 'pine', 'lime'], Y: ['orange', 'brown', 'yellow'] };
const tile = (name, ...ops) => save(draw(16, 16, ops), `tiles/${name}.png`);
const prop = (name, w, h, ...ops) => save(draw(w, h, ops), `props/${name}.png`);

export function tiles() {
  // The rock between the corridors, with a rim where it meets one: N 1, E 2, S 4, W 8.
  for (let m = 0; m < 16; m++) tile(`Rock${m}`, rect(0, 0, 16, 16, 'roof'), dot('roof2', 3, 4, 11, 9, 6, 13),
    m & 1 && [rect(0, 0, 16, 1, 'ink'), rect(0, 1, 16, 2, 'steel'), rect(0, 3, 16, 1, 'slate')], m & 4 && [rect(0, 13, 16, 2, 'steel'), rect(0, 15, 16, 1, 'ink')],
    m & 8 && [rect(0, 0, 1, 16, 'ink'), rect(1, m & 1 ? 1 : 0, 2, m & 4 ? 14 : m & 1 ? 15 : 16, 'steel')], m & 2 && [rect(15, 0, 1, 16, 'ink'), rect(13, m & 1 ? 1 : 0, 2, m & 4 ? 14 : m & 1 ? 15 : 16, 'steel')]);
  // Walls are two high: Hi over Lo. White tiles with the colour of the line, marble in the hall, brick in the old part.
  const tiled = (n, base, joint, stripe, dark) => {
    const grid = [rect(0, 0, 16, 16, base), ...[3, 7, 11, 15].map(y => line(0, y, 15, y, joint)), ...[0, 4, 8, 12].map(x => line(x, 0, x, 3, joint)), ...[2, 6, 10, 14].map(x => line(x, 4, x, 7, joint)), ...[0, 4, 8, 12].map(x => line(x, 8, x, 11, joint)), ...[2, 6, 10, 14].map(x => line(x, 12, x, 15, joint))];
    tile(`Wall${n}Hi`, grid, rect(0, 0, 16, 2, 'ink'), rect(0, 2, 16, 1, 'white'));
    tile(`Wall${n}Lo`, grid, rect(0, 4, 16, 4, stripe), line(0, 7, 15, 7, dark), rect(0, 13, 16, 2, 'slate'), line(0, 15, 15, 15, 'ink'));
  };
  for (const [n, [c, d]] of Object.entries(LINES)) tiled(n, 'white', 'pale', c, d);
  tiled('M', '#f9dcc4', '#ecc0a8', '#ee7f7f', '#c65b6a');
  const marble = [rect(0, 0, 16, 16, 'pale'), line(15, 0, 15, 15, 'fog'), dot('white', 3, 5, 4, 4, 5, 4, 10, 10, 11, 9, 12, 9), dot('fog', 7, 12, 8, 11)];
  tile('WallCHi', marble, rect(0, 0, 16, 2, 'ink'), rect(0, 2, 16, 2, 'amber'), line(0, 2, 15, 2, 'yellow'));
  tile('WallCLo', marble, rect(0, 11, 16, 4, 'steel'), line(0, 11, 15, 11, 'white'), line(0, 15, 15, 15, 'ink'));
  for (const [n, face] of [['Y', 'white'], ['C', 'pale']]) for (const h of ['Hi', 'Lo']) for (const [e, x] of [['W', 0], ['E', 11]])
    save(over(read(`tiles/Wall${n}${h}.png`), draw(16, 16, [rect(x, 0, 5, 16, 'ink'), rect(x + 1, h === 'Hi' ? 1 : 0, 3, h === 'Hi' ? 15 : 14, 'fog'), rect(x + 1, h === 'Hi' ? 1 : 0, 1, h === 'Hi' ? 15 : 14, 'white'), h === 'Lo' && rect(x + 1, 11, 3, 3, 'steel')].filter(Boolean))), `tiles/Wall${n}${h}${e}.png`);
  const bricks = (a, b) => [rect(0, 0, 16, 16, a), ...[3, 7, 11, 15].map(y => line(0, y, 15, y, b)), ...[0, 8].flatMap(x => [line(x, 0, x, 2, b), line(x, 8, x, 10, b)]), ...[4, 12].flatMap(x => [line(x, 4, x, 6, b), line(x, 12, x, 14, b)])];
  tile('WallOHi', bricks('#a3563f', '#6f3a3a'), rect(0, 0, 16, 2, 'ink'), rect(0, 2, 16, 2, 'sand'));
  tile('WallOLo', bricks('#a3563f', '#6f3a3a'), rect(0, 12, 16, 3, 'umber'), line(0, 15, 15, 15, 'ink'));

  const slab = (a, b, c) => [rect(0, 0, 16, 16, a), line(0, 15, 15, 15, b), line(15, 0, 15, 15, b), dot(c, 3, 3, 9, 5, 5, 11, 12, 12)];
  tile('Hall1', slab('cream', 'sand', 'white')); tile('Hall2', slab('#e6d8ba', '#cfbf99', 'cream'));
  // the same under a wall, in its shadow
  const shade = (a, b) => [rect(0, 0, 15, 4, a), rect(0, 0, 15, 2, b)];
  tile('Hall1S', slab('cream', 'sand', 'white'), shade('sand', '#c9b78f')); tile('Hall2S', slab('#e6d8ba', '#cfbf99', 'cream'), shade('#cfbf99', '#bfae86'));
  const way = slab('#e7eaf0', '#cfd5e2', 'white');
  tile('Way', way);
  // The coloured lines on the floor that lead to each platform: which sides they leave by, as above.
  for (const [n, [c, d]] of Object.entries(LINES)) for (let m = 1; m < 16; m++) tile(`Way${n}${m}`, way, rect(6, 6, 4, 4, c),
    m & 1 && rect(6, 0, 4, 6, c), m & 4 && rect(6, 10, 4, 6, c), m & 2 && rect(10, 6, 6, 4, c), m & 8 && rect(0, 6, 6, 4, c),
    !(m & 4) && line(6, 9, 9, 9, d), m & 2 && line(10, 9, 15, 9, d), m & 8 && line(0, 9, 5, 9, d));
  tile('Mall1', rect(0, 0, 16, 16, '#f3e3d3'), poly([[8, 0], [15, 7], [8, 15], [0, 7]], '#eacdb5'), dot('white', 8, 4, 5, 7));
  tile('Mall2', rect(0, 0, 16, 16, '#dfa892'), line(0, 0, 15, 0, '#c98a7c'), line(0, 15, 15, 15, '#c98a7c'), rect(6, 6, 4, 4, '#f3e3d3'));
  tile('Platform', slab('#cfd3dd', '#b4bacb', 'pale'));
  const bumps = y => [rect(0, y, 16, 5, 'yellow'), ...[1, 5, 9, 13].map(x => rect(x, y + 1, 2, 2, 'amber')), line(0, y + 4, 15, y + 4, 'amber')];
  tile('EdgeTop', slab('#cfd3dd', '#b4bacb', 'pale'), rect(0, 0, 16, 3, 'white'), line(0, 3, 15, 3, 'steel'), bumps(7));
  tile('EdgeBottom', slab('#cfd3dd', '#b4bacb', 'pale'), rect(0, 12, 16, 4, 'white'), line(0, 15, 15, 15, 'steel'), bumps(4));
  const gravel = [rect(0, 0, 16, 16, 'night'), dither(0, 0, 16, 16, 'slate', 0.22, { pattern: 'noise', seed: 7 }), dither(0, 0, 16, 16, 'ink', 0.2, { pattern: 'noise', seed: 3 })];
  tile('Gravel', gravel);
  tile('Track', gravel, rect(2, 0, 3, 16, 'umber'), rect(10, 0, 3, 16, 'umber'), rect(0, 6, 16, 2, 'fog'), line(0, 8, 15, 8, 'ink'));
  tile('Tunnel', rect(0, 0, 16, 16, 'ink'), line(0, 5, 15, 5, 'night'), line(0, 9, 15, 9, 'wine'), line(0, 10, 15, 10, 'night'));
  tile('OldFloor', rect(0, 0, 16, 16, '#8a7564'), rect(0, 0, 8, 8, '#9d8871'), rect(8, 8, 8, 8, '#9d8871'), dot('#6e5b52', 2, 3, 11, 5, 5, 12, 13, 13));
  tile('Stone1', slab('#a7a3b5', '#8783a0', '#bdb9c6')); tile('Stone2', slab('#9893aa', '#7d7896', '#a7a3b5'));
  tile('Grass', rect(0, 0, 16, 16, '#4b8f63'), dither(0, 0, 16, 16, 'green', 0.3, { pattern: 'value', seed: 4 }), dot('lime', 3, 4, 4, 3, 11, 10, 12, 9));
  tile('Road', rect(0, 0, 16, 16, 'slate'), dither(0, 0, 16, 16, 'roof2', 0.2, { pattern: 'noise', seed: 9 }));
  tile('Kerb', rect(0, 0, 16, 16, 'slate'), rect(0, 0, 16, 5, 'fog'), line(0, 5, 15, 5, 'ink'));
  tile('Dusk', rect(0, 0, 16, 16, 'plum'), dot('violet', 4, 5), dot('pink', 12, 11));

  // Stairs. Up and Down are two high where they are set in a wall; Side ones lie beside the floor.
  tile('StairsHi', rect(0, 0, 16, 16, 'ink'), ...[2, 5, 8, 11, 14].map((y, i) => rect(0, y, 16, 2, ['roof2', 'slate', 'slate', 'steel', 'steel'][i])));
  tile('StairsLo', rect(0, 0, 16, 16, 'slate'), ...[0, 4, 8, 12].map((y, i) => [rect(0, y, 16, 3, ['steel', 'fog', 'fog', 'pale'][i]), line(0, y, 15, y, 'yellow')]));
  tile('StairsDown', rect(0, 0, 16, 16, 'ink'), ...[0, 4, 8, 12].map((y, i) => [rect(0, y, 16, 3, ['pale', 'fog', 'steel', 'slate'][i]), line(0, y + 2, 15, y + 2, 'amber')]));
  tile('StairsWest', rect(0, 0, 16, 16, 'ink'), ...[12, 8, 4, 0].map((x, i) => [rect(x, 0, 3, 16, ['pale', 'fog', 'steel', 'slate'][i]), line(x, 0, x, 15, 'amber')]));
  tile('StairsEast', rect(0, 0, 16, 16, 'ink'), ...[1, 5, 9, 13].map((x, i) => [rect(x, 0, 3, 16, ['pale', 'fog', 'steel', 'slate'][i]), line(x + 2, 0, x + 2, 15, 'amber')]));
  tile('ArchHi', bricks('#a3563f', '#6f3a3a'), rect(2, 4, 12, 12, 'ink'), rect(4, 2, 8, 2, 'ink'), line(2, 4, 4, 2, 'sand'), line(13, 4, 11, 2, 'sand'), line(1, 5, 1, 15, 'sand'), line(14, 5, 14, 15, 'sand'));
  tile('ArchLo', bricks('#a3563f', '#6f3a3a'), rect(2, 0, 12, 16, 'ink'), line(1, 0, 1, 15, 'sand'), line(14, 0, 14, 15, 'sand'), rect(3, 10, 10, 6, 'amber'), rect(4, 7, 8, 3, 'brown'));
}

export const badge = (x, y, letter, c) => [oval(x, y, 11, 11, 'white'), oval(x + 1, y + 1, 9, 9, c), text(x + 4, y + 2, letter, 'white')];
export const arrow = (x, y, way, c = 'white') => ({
  left: [line(x, y + 3, x + 7, y + 3, c), line(x, y + 3, x + 3, y, c), line(x, y + 3, x + 3, y + 6, c), line(x + 1, y + 3, x + 4, y, c), line(x + 1, y + 3, x + 4, y + 6, c)],
  right: [line(x, y + 3, x + 7, y + 3, c), line(x + 7, y + 3, x + 4, y, c), line(x + 7, y + 3, x + 4, y + 6, c), line(x + 6, y + 3, x + 3, y, c), line(x + 6, y + 3, x + 3, y + 6, c)],
  up: [line(x + 3, y, x + 3, y + 7, c), line(x + 3, y, x, y + 3, c), line(x + 3, y, x + 6, y + 3, c), line(x + 3, y + 1, x, y + 4, c), line(x + 3, y + 1, x + 6, y + 4, c)],
  down: [line(x + 3, y, x + 3, y + 7, c), line(x + 3, y + 7, x, y + 4, c), line(x + 3, y + 7, x + 6, y + 4, c), line(x + 3, y + 6, x, y + 3, c), line(x + 3, y + 6, x + 6, y + 3, c)],
}[way]);

// a soft shadow, the same for everything that stands on the floor
const shadow = (x, y, w, h = 5) => ({ ...oval(x, y, w, h, '#2b244055') });
// the same with an outline round the thing, but not round its shadow
const stand = (name, w, h, under, ...ops) => save(over(draw(w, h, [under]), draw(w, h, [ops, outline()])), `props/${name}.png`);
export function props() {
  for (const [n, [c, d, l]] of Object.entries(LINES)) {
    for (const way of ['left', 'right', 'up', 'down'])   // the lit boxes over the passages
      prop(`Sign${n}_${way}`, 32, 16, box(0, 1, 32, 14, 'night'), rect(1, 12, 30, 2, c), n === 'Y' ? [rect(3, 3, 9, 8, 'yellow'), text(6, 3, 'H', 'ink')] : badge(2, 1, n, c), arrow(20, 3, way));
    prop(`Pillar${n}`, 16, 40, shadow(0, 34, 16, 6), box(2, 0, 12, 38, 'white'), rect(3, 1, 3, 36, 'white'), rect(10, 1, 3, 36, 'fog'), rect(8, 1, 2, 36, 'pale'), rect(3, 8, 10, 11, c), rect(10, 8, 3, 11, d), n === 'Y' ? middle(3, 10, 10, 'H', 'white') : middle(3, 10, 10, n, 'white'), rect(3, 33, 10, 4, 'slate'));
    if (n !== 'Y') prop(`Train${n}`, 160, 48,   // one carriage; three make a train
      rect(1, 4, 158, 38, 'ink'), rect(2, 5, 156, 36, 'white'), rect(3, 2, 154, 4, 'ink'), rect(4, 3, 152, 2, 'fog'), rect(30, 0, 24, 3, 'slate'), rect(106, 0, 24, 3, 'slate'),
      rect(2, 28, 156, 6, c), rect(2, 34, 156, 2, d), rect(2, 36, 156, 5, 'pale'), line(2, 6, 157, 6, l),
      ...[6, 58, 82, 134].map(x => [box(x, 10, 20, 15, 'night'), rect(x + 1, 11, 18, 5, 'glass'), poly([[x + 3, 23], [x + 11, 11], [x + 14, 11], [x + 6, 23]], 'slate')]),
      ...[31, 107].map(x => [box(x, 8, 22, 33, 'pale'), line(x + 11, 9, x + 11, 39, 'ink'), box(x + 2, 11, 8, 14, 'glass', 'steel'), box(x + 13, 11, 7, 14, 'glass', 'steel'), rect(x + 1, 28, 9, 6, c), rect(x + 12, 28, 9, 6, c)]),
      ...[8, 26, 122, 140].map(x => [oval(x, 38, 10, 10, 'ink'), oval(x + 3, 41, 4, 4, 'steel')]));
  }
  prop('SignMall', 32, 16, box(0, 1, 32, 14, 'wine'), rect(1, 12, 30, 2, 'yellow'), middle(0, 32, 3, 'MALL', 'white'));
  prop('SignExit', 32, 16, box(0, 1, 32, 14, 'yellow'), text(3, 3, '出', 'ink'), box(13, 4, 7, 7, 'yellow'), arrow(22, 4, 'up', 'ink'));
  prop('SignName', 64, 20, box(0, 1, 64, 18, 'white'), rect(1, 14, 62, 4, 'red'), middle(0, 64, 4, 'SANCHUAN', 'ink'));
  prop('Gate', 16, 24, shadow(0, 19, 16), box(2, 5, 12, 17, 'fog'), rect(3, 6, 10, 4, 'white'), box(4, 6, 6, 4, 'blue'), rect(5, 7, 3, 1, 'sky'), rect(11, 7, 2, 2, 'lime'), rect(3, 11, 10, 2, 'orange'), rect(11, 13, 2, 8, 'steel'), box(4, 14, 7, 6, 'night'), arrow(4, 13, 'up', 'lime'), rect(0, 14, 2, 5, 'red'), rect(14, 14, 2, 5, 'red'));
  prop('Rail', 16, 16, rect(0, 3, 16, 3, 'ink'), rect(0, 3, 16, 1, 'white'), rect(0, 4, 16, 1, 'fog'), rect(0, 9, 16, 1, 'steel'), rect(7, 3, 3, 13, 'ink'), rect(8, 4, 1, 11, 'pale'));
  prop('InfoDesk', 80, 32, box(0, 12, 80, 20, 'pine'), rect(1, 13, 78, 5, 'cream'), line(1, 18, 78, 18, 'ink'), rect(1, 27, 78, 2, 'yellow'), oval(34, 18, 12, 10, 'white'), rect(39, 20, 2, 1, 'pine'), rect(39, 22, 2, 5, 'pine'),
    box(6, 4, 13, 10, 'slate'), rect(8, 6, 9, 5, 'sky'), box(60, 9, 12, 5, 'white'), rect(62, 7, 9, 3, 'pink'), box(24, 9, 6, 5, 'red'));
  const face = (x, y, r, hands) => [oval(x, y, r, r, 'ink'), oval(x + 1, y + 1, r - 2, r - 2, 'white'), hands];
  prop('HallClock', 32, 64, shadow(3, 56, 26, 8), box(7, 50, 18, 11, 'steel'), rect(8, 51, 16, 3, 'pale'), box(12, 26, 8, 26, 'amber'), rect(13, 27, 2, 24, 'yellow'), box(3, 3, 26, 26, 'amber'), rect(4, 4, 24, 2, 'yellow'), face(6, 6, 20, [line(16, 16, 16, 9, 'ink'), line(16, 16, 20, 19, 'ink'), dot('red', 16, 16), dot('steel', 15, 8, 23, 16, 15, 23, 8, 16)]), poly([[10, 3], [16, 0], [22, 3]], 'ink'));
  prop('MallClock', 32, 56, shadow(2, 48, 28, 8), box(6, 40, 20, 14, 'green'), rect(7, 41, 18, 3, 'lime'), dot('pink', 9, 46, 14, 49, 20, 46), dot('yellow', 11, 49, 17, 46, 22, 49), box(13, 26, 6, 15, 'brown'),
    oval(2, 2, 28, 28, 'ink'), oval(3, 3, 26, 26, 'pink'), poly([[3, 7], [4, 0], [11, 3]], 'ink'), poly([[28, 7], [27, 0], [20, 3]], 'ink'), poly([[5, 6], [5, 2], [9, 4]], 'pink'), poly([[26, 6], [26, 2], [22, 4]], 'pink'), face(7, 7, 18, [line(16, 16, 16, 10, 'ink'), line(16, 16, 12, 18, 'ink'), dot('red', 16, 16)]));   // a cat, of course
  // Coin lockers: small ones over big ones, numbers, keys in the empty ones, and one somebody forgot to shut.
  const locker = (x, y, w, h, n, state) => { const c = state === 'taken' ? 'orange' : '#f6b26b'; return [box(x, y, w + 1, h + 1, c), line(x + 1, y + 1, x + w - 1, y + 1, state === 'taken' ? '#f6b26b' : 'cream'), line(x + 1, y + h - 1, x + w - 1, y + h - 1, '#c96a2b'), rect(x + 2, y + 3, 4, 3, 'white'), dot('ink', x + 2 + n % 3, y + 4, x + 3 + n % 2, y + 5),
    state === 'open' ? [rect(x + 1, y + 1, w - 1, h - 1, 'umber'), rect(x + 1, y + 1, w - 1, 2, 'ink'), rect(x + 2, y + h - 5, 6, 4, 'red'), line(x + 3, y + h - 6, x + 6, y + h - 6, 'ink'), box(x + w - 2, y - 1, 5, h + 3, '#f6b26b')] : state === 'taken' ? rect(x + w - 3, y + 4, 2, 2, 'wine') : [rect(x + w - 3, y + 4, 2, 2, 'ink'), rect(x + w - 3, y + 6, 1, 3, 'yellow'), dot('green', x + w - 2, y + 7)]]; };
  const bank = (open, seed) => [rect(0, 0, 48, 32, 'ink'), ...[0, 1, 2, 3].flatMap(i => [locker(i * 12, 0, 12, 10, i + seed, (i + seed) % 3 ? 'taken' : 'free'), i === open ? null : locker(i * 12, 10, 12, 10, i * 2 + seed, (i * 2 + seed) % 4 ? 'free' : 'taken'), locker(i * 12, 20, 12, 11, i + 3, (i + seed) % 2 ? 'taken' : 'free')]), open >= 0 && locker(open * 12, 10, 12, 10, 1, 'open')].filter(Boolean);
  prop('LockersA', 48, 32, bank(2, 0)); prop('LockersB', 48, 32, bank(-1, 1));
  const vending = (c, d) => [box(0, 0, 16, 32, c), rect(13, 1, 2, 30, d), box(1, 3, 12, 14, 'white'), ...[4, 9].flatMap((y, i) => [2, 5, 8].map((x, j) => [rect(x + 1, y, 2, 4, ['red', 'green', 'blue', 'orange', 'yellow', 'violet'][i * 3 + j]), line(x, y + 4, x + 3, y + 4, 'fog')])), rect(3, 20, 8, 1, 'white'), box(2, 23, 10, 6, 'ink'), rect(3, 26, 8, 2, 'slate')];
  prop('VendingBlue', 16, 32, vending('blue', 'navy')); prop('VendingRed', 16, 32, vending('red', 'wine'));
  prop('Bench', 48, 24, shadow(0, 18, 48, 6), ...[3, 23, 42].map(x => box(x, 13, 3, 9, 'slate')), box(1, 0, 46, 9, 'orange'), line(2, 1, 45, 1, 'yellow'), line(2, 7, 45, 7, '#c96a2b'), ...[16, 31].map(x => line(x, 1, x, 7, '#c96a2b')), box(0, 9, 48, 7, '#f6a04f'), line(1, 10, 46, 10, 'yellow'), rect(1, 13, 46, 2, '#c96a2b'), ...[16, 31].map(x => line(x, 10, x, 14, '#c96a2b')), ...[0, 22, 44].map(x => [box(x, 6, 4, 9, 'slate'), rect(x + 1, 7, 2, 2, 'fog')]));
  prop('Plant', 16, 28, shadow(1, 23, 14), ...[[1, 8], [4, 2], [8, 0], [12, 3], [14, 9]].map(([x, y], i) => [poly([[6, 17], [x, y], [9, 17]], 'pine'), line(8, 17, x, y, i % 2 ? 'green' : 'lime')]), box(3, 16, 10, 12, 'cream'), rect(4, 19, 8, 2, 'red'));
  const bin = (x, c, d, hole) => [box(x, 4, 11, 18, 'pale'), rect(x + 8, 5, 2, 16, 'fog'), box(x, 2, 11, 5, c), line(x + 1, 3, x + 9, 3, d), hole, rect(x + 2, 17, 6, 2, c)];
  const round = x => [oval(x + 2, 8, 7, 7, 'ink'), line(x + 4, 13, x + 6, 13, 'slate')], slot = x => [rect(x + 2, 10, 7, 3, 'ink'), line(x + 3, 12, x + 7, 12, 'slate')];
  prop('Bin', 16, 24, shadow(1, 18, 15, 6), bin(2, 'blue', 'sky', round(2)));
  prop('Bins', 32, 24, shadow(0, 18, 32, 6), bin(0, 'blue', 'sky', round(0)), bin(10, 'green', 'lime', round(10)), bin(20, 'orange', 'yellow', slot(20)));
  prop('Tickets', 48, 32, ...[0, 16, 32].map((x, i) => [box(x, 0, 16, 32, 'pale'), rect(x + 1, 1, 14, 4, ['red', 'blue', 'green'][i]), box(x + 2, 7, 8, 8, 'night'), rect(x + 3, 8, 6, 3, 'sky'), rect(x + 11, 8, 3, 1, 'ink'), rect(x + 11, 11, 3, 1, 'ink'), box(x + 3, 21, 10, 5, 'ink'), rect(x + 11, 14, 2, 2, 'lime')]));
  prop('MapBoard', 48, 32, box(0, 0, 48, 28, 'white'), rect(4, 28, 3, 4, 'ink'), rect(41, 28, 3, 4, 'ink'), rect(1, 1, 46, 3, 'slate'), rect(5, 9, 24, 2, 'red'), rect(27, 9, 2, 14, 'red'), rect(8, 18, 34, 2, 'blue'), rect(40, 8, 2, 12, 'blue'), rect(15, 6, 2, 18, 'green'), rect(15, 23, 20, 2, 'green'), ...[[14, 8], [26, 17], [39, 13], [14, 17], [6, 8]].map(([x, y]) => [rect(x, y, 4, 4, 'ink'), rect(x + 1, y + 1, 2, 2, 'white')]));
  const poster = (n, c, ...ops) => prop(`Poster${n}`, 16, 20, box(0, 0, 16, 20, c), ops);
  poster('Sun', 'red', oval(4, 4, 8, 8, 'yellow'), rect(1, 13, 14, 6, 'navy'), poly([[2, 13], [7, 8], [12, 13]], 'white'));
  poster('Noodles', 'cream', oval(3, 8, 10, 7, 'red'), rect(3, 8, 10, 2, 'yellow'), line(5, 2, 5, 9, 'brown'), line(8, 2, 7, 9, 'brown'), rect(3, 16, 10, 1, 'ink'));
  poster('Idol', 'pink', oval(4, 3, 8, 9, 'violet'), rect(6, 6, 5, 5, 'skin'), rect(4, 12, 9, 7, 'white'), dot('ink', 7, 8, 9, 8));
  poster('Exit', 'yellow', middle(0, 16, 3, '43', 'ink'), rect(3, 12, 10, 1, 'ink'), rect(3, 15, 7, 1, 'ink'));

  // Shop fronts, three cells wide on a wall.
  const front = (n, c, d, sign, ink, ...ops) => prop(`Shop${n}`, 48, 32, box(0, 0, 48, 32, 'umber'), box(1, 8, 46, 23, 'night'), ops, rect(1, 1, 46, 9, c), line(1, 9, 46, 9, d), middle(0, 48, 1, sign, ink), ...Array.from({ length: 6 }, (_, i) => rect(1 + i * 8, 10, i % 2 ? 6 : 8, 3, i % 2 ? 'white' : c)));
  const shelves = (...cs) => /* 7: steps through any number of colours */ [rect(2, 13, 44, 17, 'amber'), ...[19, 26].map((y, r) => [line(3, y + 1, 44, y + 1, 'brown'), ...Array.from({ length: 13 }, (_, i) => rect(4 + i * 3, y - 2 - ((i * 7 + r) % 3), 2, 3 + ((i * 7 + r) % 3), cs[(i * 7 + (i >> 2) + r) % cs.length]))])];
  front('Books', 'pine', 'ink', '本 BOOKS', 'white', shelves('red', 'blue', 'cream', 'violet', 'green'));
  front('Drugs', 'white', 'fog', '薬 24H', 'green', shelves('white', 'sky', 'pink', 'lime'));
  front('Toys', 'violet', 'plum', 'ガチャ', 'yellow', rect(2, 13, 44, 17, 'plum'), ...[4, 15, 26, 37].map((x, i) => [box(x, 14, 9, 15, ['red', 'sky', 'yellow', 'lime'][i]), oval(x + 1, 15, 7, 6, 'white'), dot('pink', x + 3, 17), dot('blue', x + 5, 18), rect(x + 3, 24, 3, 3, 'ink')]));
  front('Clothes', 'pink', 'wine', 'ふく SALE', 'white', rect(2, 13, 44, 17, 'cream'), ...[5, 15, 25, 35].map((x, i) => [poly([[x, 17], [x + 3, 15], [x + 5, 15], [x + 8, 17], [x + 7, 19], [x + 6, 19], [x + 6, 26], [x + 2, 26], [x + 2, 19], [x + 1, 19]], ['blue', 'red', 'green', 'violet'][i])]));
  front('Bakery', 'orange', 'brown', 'パン', 'white', shelves('sand', 'amber', 'cream', 'tan'));
  front('Closed', 'steel', 'slate', 'ー', 'fog', rect(2, 10, 44, 20, 'fog'), ...Array.from({ length: 10 }, (_, i) => line(2, 11 + i * 2, 45, 11 + i * 2, 'steel')), box(18, 17, 12, 8, 'white'), line(20, 20, 27, 20, 'red'), line(20, 22, 25, 22, 'ink'));
  const lantern = (x, y) => [oval(x, y, 7, 8, 'wine'), oval(x + 1, y, 5, 8, 'red'), line(x + 2, y + 2, x + 2, y + 5, 'orange'), rect(x + 2, y - 1, 3, 1, 'ink'), rect(x + 2, y + 8, 3, 1, 'yellow')];
  prop('NoodleStall', 80, 48, box(0, 27, 80, 20, 'brown'), ...Array.from({ length: 9 }, (_, i) => line(8 + i * 8, 32, 8 + i * 8, 45, 'umber')), rect(1, 28, 78, 4, 'sand'), line(1, 32, 78, 32, 'ink'), box(2, 6, 4, 22, 'umber'), box(74, 6, 4, 22, 'umber'), box(0, 0, 80, 9, 'red'), rect(1, 1, 78, 2, 'orange'), ...[8, 22, 36, 50, 64].map(x => rect(x, 9, 10, 6, 'navy')), text(9, 8, 'ラ', 'white'), text(23, 8, 'ー', 'white'), text(37, 8, 'メ', 'white'), text(51, 8, 'ン', 'white'), lantern(7, 16), lantern(66, 16), box(18, 22, 12, 8, 'steel'), oval(20, 20, 8, 4, 'fog'), oval(38, 25, 9, 5, 'white'), rect(39, 25, 7, 2, 'yellow'), oval(52, 25, 9, 5, 'white'), rect(53, 25, 7, 2, 'yellow'));
  prop('Stool', 16, 16, oval(2, 4, 12, 7, 'ink'), oval(3, 5, 10, 4, 'red'), rect(4, 10, 2, 5, 'ink'), rect(10, 10, 2, 5, 'ink'));
  prop('PhotoBooth', 32, 40, shadow(0, 34, 32, 6), box(0, 2, 32, 36, 'pink'), rect(1, 3, 30, 2, '#fbc6cc'), rect(1, 34, 30, 3, 'wine'), box(0, 0, 32, 12, 'white'), middle(0, 31, 2, 'PHOTO', 'wine'), box(2, 13, 16, 19, 'night'), rect(3, 28, 14, 3, 'roof2'), rect(3, 14, 13, 13, 'violet'), ...[5, 9, 13].map(x => line(x, 14, x, 26, 'plum')), line(3, 13, 16, 13, 'fog'), rect(4, 31, 4, 3, 'wine'),
    ...[13, 20, 27].map((y, i) => [box(20, y, 10, 8, 'white'), rect(21, y + 1, 8, 5, ['sky', 'yellow', 'lime'][i]), rect(23, y + 2, 4, 4, 'skin'), rect(23, y + 1, 4, 1, 'umber'), dot('ink', 24, y + 3, 26, y + 3)]));
  // what people left, and what the cleaner put there because of it
  stand('WetFloor', 16, 20, shadow(1, 15, 14), poly([[3, 17], [6, 1], [9, 1], [12, 17]], 'yellow'), line(4, 16, 11, 16, 'amber'), poly([[7, 5], [5, 10], [9, 10]], 'ink'), rect(7, 12, 1, 2, 'ink'));
  stand('Bucket', 16, 16, shadow(2, 11, 13), poly([[3, 6], [12, 6], [11, 14], [4, 14]], 'sky'), line(4, 7, 4, 13, 'glass'), rect(3, 5, 10, 2, 'glass'), rect(5, 5, 6, 1, 'blue'), line(3, 4, 7, 2, 'steel'), line(12, 4, 8, 2, 'steel'));
  stand('Umbrella', 16, 20, shadow(3, 15, 11, 4), poly([[7, 3], [4, 14], [8, 17], [11, 14]], 'violet'), line(8, 4, 8, 16, 'plum'), line(6, 6, 5, 13, '#a98be0'), line(8, 0, 8, 3, 'brown'), line(9, 0, 10, 1, 'brown'));
  const cat = tail => [shadow(0, 23, 16), box(1, 11, 14, 15, 'green'), rect(2, 12, 2, 13, 'lime'), rect(2, 17, 12, 1, 'pine'), rect(2, 21, 12, 1, 'pine'), dot('ink', 3, 26, 12, 26), rect(10, 13, 3, 3, 'yellow'),
    oval(1, 4, 14, 8, 'ink'), oval(2, 5, 12, 6, 'white'), rect(8, 5, 4, 3, 'orange'), rect(11, 8, 2, 2, 'slate'), poly([[2, 6], [2, 2], [5, 5]], 'ink'), poly([[7, 5], [7, 2], [5, 5]], 'ink'), oval(1, 4, 7, 6, 'white'), dot('orange', 2, 4, 6, 4, 6, 5), dot('ink', 1, 5, 1, 8), line(2, 7, 3, 7, 'ink'), line(5, 7, 6, 7, 'ink'), dot('pink', 4, 8), tail];
  prop('SuitcaseCat', 16, 28, cat([line(14, 9, 15, 6, 'ink'), line(13, 9, 14, 7, 'white')])); prop('SuitcaseCat_2', 16, 28, cat([line(14, 9, 15, 11, 'ink'), line(13, 9, 14, 10, 'white')]));
  prop('Crates', 32, 28, box(0, 12, 16, 16, 'brown'), box(16, 12, 16, 16, 'tan'), box(7, 0, 16, 13, 'tan'), line(1, 20, 14, 20, 'umber'), line(17, 20, 30, 20, 'brown'), rect(12, 4, 6, 3, 'cream'));
  stand('Cone', 16, 16, shadow(1, 11, 15), box(2, 12, 12, 4, 'orange'), poly([[4, 12], [7, 1], [8, 1], [11, 12]], 'orange'), rect(6, 5, 4, 2, 'white'));
  prop('Barrier', 32, 20, shadow(0, 15, 32), box(0, 2, 32, 9, 'yellow'), ...[2, 10, 18, 26].map(x => poly([[x, 9], [x + 3, 3], [x + 6, 3], [x + 3, 9]], 'ink')), rect(3, 11, 3, 9, 'steel'), rect(26, 11, 3, 9, 'steel'));
  prop('Ladder', 16, 48, ...[3, 12].map(x => rect(x, 0, 2, 48, 'orange')), ...[4, 12, 20, 28, 36, 44].map(y => rect(3, y, 11, 2, 'yellow')), outline());
  prop('WallLamp', 16, 16, box(5, 3, 6, 3, 'umber'), oval(3, 5, 10, 9, 'amber'), oval(5, 6, 6, 6, 'yellow'), oval(6, 7, 3, 3, 'white'));
  prop('StreetLamp', 16, 48, box(6, 14, 4, 32, 'umber'), box(3, 43, 10, 5, 'umber'), box(3, 3, 10, 12, 'yellow'), rect(5, 5, 4, 6, 'white'), rect(4, 1, 8, 3, 'ink'));
  prop('BigLantern', 32, 48, line(15, 0, 15, 6, 'ink'), line(16, 0, 16, 6, 'ink'), box(9, 5, 14, 4, 'ink'), oval(1, 7, 30, 34, 'ink'), oval(2, 8, 28, 32, 'red'), oval(5, 9, 14, 29, 'orange'), ...[14, 20, 26, 32].map(y => line(3, y, 28, y, 'wine')), oval(9, 16, 14, 16, 'ink'), oval(12, 19, 8, 10, 'yellow'), box(9, 38, 14, 4, 'ink'), rect(15, 42, 2, 6, 'yellow'));
  prop('Tree', 48, 56, shadow(10, 48, 28, 8), box(20, 32, 8, 21, 'brown'), ...[[1, 12, 26, 26], [20, 10, 27, 28], [9, 0, 30, 28]].map(a => oval(...a, 'ink')), ...[[2, 13, 24, 24], [21, 11, 25, 26], [10, 1, 28, 26]].map(a => oval(...a, 'pink')), ...[[4, 14, 14, 10], [13, 3, 15, 11], [27, 13, 12, 9]].map(a => oval(...a, '#fbc6cc')), dot('red', 9, 28, 18, 22, 30, 30, 38, 24, 24, 16, 34, 9));
  // The old front of the station, with the way out in its middle.
  prop('OldFront', 160, 80, box(0, 22, 160, 58, '#a3563f'), ...Array.from({ length: 13 }, (_, i) => line(1, 26 + i * 4, 158, 26 + i * 4, '#824538')), box(50, 4, 60, 76, '#b7654a'), ...Array.from({ length: 17 }, (_, i) => line(51, 10 + i * 4, 108, 10 + i * 4, '#96503e')), poly([[46, 6], [79, 0], [80, 0], [113, 6]], 'umber'), rect(0, 20, 50, 4, 'sand'), rect(110, 20, 50, 4, 'sand'),
    ...[8, 28, 118, 138].map(x => [box(x, 34, 14, 26, 'sand'), box(x + 2, 36, 10, 22, 'yellow'), line(x + 6, 37, x + 6, 56, 'brown'), line(x + 3, 46, x + 10, 46, 'brown')]),
    oval(68, 10, 24, 24, 'ink'), oval(69, 11, 22, 22, 'sand'), oval(72, 14, 16, 16, 'white'), oval(76, 16, 8, 12, 'ink'), oval(78, 18, 4, 8, 'white'), box(64, 40, 32, 40, 'sand'), box(67, 43, 26, 37, 'ink'), rect(68, 60, 24, 20, 'umber'), rect(70, 70, 20, 10, 'amber'), box(58, 34, 44, 10, 'navy'), middle(58, 44, 35, 'EXIT 0', 'white'));
  prop('Puddle', 32, 16, oval(1, 3, 30, 11, 'steel'), oval(3, 4, 24, 7, 'sky'), line(8, 6, 14, 6, 'white'));
  prop('Hedge', 32, 20, box(0, 3, 32, 17, 'pine'), dither(1, 4, 30, 12, 'green', 0.45, { pattern: 'value', seed: 2, scale: 3 }), dot('pink', 6, 6, 15, 9, 25, 6), dot('lime', 10, 5, 20, 6));
}

// What the player can find, 16x16, and the things on the map that have something to say.
export function things() {
  // Drawn in the bag from items/, lying on a map from props/.
  const item = (n, ...ops) => { const p = draw(16, 16, ops); save(p, `items/${n}.png`); save(p, `props/${n}.png`); }, npc = (n, w, h, ...ops) => save(draw(w, h, ops), `npcs/${n}_Down.png`);
  for (const [n, k] of [['Red', 'R'], ['Blue', 'B'], ['Green', 'G']]) {   // hand-painted on enamel, chipped
    const [c, d] = LINES[k], art = (x, y) => [box(x, y + 2, 16, 12, 'cream'), line(x + 1, y + 12, x + 14, y + 12, 'sand'), poly([[x + 3, y + 6], [x + 8, y + 6], [x + 8, y + 4], [x + 13, y + 8], [x + 8, y + 11], [x + 8, y + 9], [x + 3, y + 9]], c), line(x + 3, y + 9, x + 7, y + 9, d), dot('umber', x + 1, y + 3, x + 2, y + 3, x + 14, y + 11)];
    item(`${n}Arrow`, art(0, 0)); npc(`${n}Arrow`, 16, 16, art(0, 0));
    if (k === 'R') save(mirror(draw(16, 16, art(0, 0).flat())), 'npcs/RedArrowLeft_Down.png');   // the way in turns left first
  }
  item('OldMap', box(1, 2, 14, 12, 'sand'), line(5, 3, 5, 12, 'tan'), line(10, 3, 10, 12, 'tan'), line(3, 10, 7, 5, 'red'), line(7, 5, 12, 6, 'red'), oval(10, 4, 4, 4, 'ink'), dot('white', 11, 5, 12, 5));
  item('ServiceKey', oval(1, 4, 8, 8, 'ink'), oval(2, 5, 6, 6, 'yellow'), oval(4, 7, 2, 2, 'ink'), box(8, 6, 7, 4, 'yellow'), rect(11, 9, 1, 3, 'ink'), rect(13, 9, 1, 3, 'ink'));
  item('BusinessCard', box(1, 4, 14, 9, 'white'), rect(3, 6, 4, 4, 'blue'), line(8, 7, 12, 7, 'ink'), line(8, 9, 11, 9, 'steel'));
  item('ErhuCase', poly([[2, 13], [10, 1], [14, 4], [6, 15]], 'brown'), line(5, 12, 11, 4, 'tan'), outline());
  item('PlayersPass', box(2, 3, 12, 12, 'violet'), rect(4, 5, 8, 3, 'white'), rect(5, 9, 6, 1, 'pink'), rect(5, 11, 4, 1, 'pink'), line(8, 0, 8, 3, 'red'));
  item('HotCoffee', box(4, 3, 8, 12, 'brown'), rect(5, 6, 6, 4, 'cream'), rect(5, 3, 6, 1, 'pale'), dot('fog', 7, 1, 9, 0));
  item('Photo', box(1, 2, 14, 12, 'white'), rect(3, 4, 10, 8, 'violet'), oval(6, 4, 4, 5, 'red'), rect(3, 10, 10, 2, 'plum'));
  // Two cells wide, in the second and third of three: people's pictures are drawn with their middle on their cell.
  const wide = (n, h, ...ops) => save(over(draw(48, h, []), draw(32, h, ops), 16, 0), `npcs/${n}_Down.png`);
  npc('HelpPoint', 16, 32, shadow(1, 26, 14, 6), box(6, 12, 4, 18, 'steel'), box(2, 0, 12, 16, 'yellow'), middle(2, 12, 0, 'i', 'ink'), box(4, 9, 8, 5, 'night'), dot('lime', 6, 11), dot('fog', 8, 11, 9, 11));
  npc('Shutter', 16, 32, box(0, 0, 16, 32, 'fog'), rect(1, 1, 14, 4, 'slate'), ...Array.from({ length: 12 }, (_, i) => line(1, 6 + i * 2, 14, 6 + i * 2, 'steel')), box(5, 24, 6, 4, 'yellow'), dot('ink', 8, 26));
  npc('VendingCoffee', 16, 32, box(0, 0, 16, 32, 'umber'), rect(13, 1, 2, 30, 'ink'), box(1, 3, 12, 14, 'cream'), ...[2, 5, 8].flatMap(x => [rect(x + 1, 5, 2, 4, 'brown'), rect(x + 1, 11, 2, 4, 'red')]), rect(2, 19, 10, 2, 'orange'), dot('yellow', 3, 19, 6, 19, 9, 19), box(2, 24, 10, 6, 'ink'), rect(3, 27, 8, 2, 'slate'));
  npc('TapedPoster', 16, 20, box(0, 0, 16, 20, 'sky'), oval(3, 4, 10, 9, 'white'), middle(0, 16, 4, '!', 'red'), dot('cream', 0, 0, 1, 0, 0, 1, 15, 0, 14, 0, 15, 1), poly([[11, 19], [15, 14], [15, 19]], 'cream'), line(3, 15, 9, 15, 'ink'));
  wide('NoticeBoard', 20, box(0, 0, 32, 20, 'tan'), box(2, 3, 9, 11, 'white', 'umber'), box(13, 2, 8, 8, 'yellow', 'umber'), box(22, 5, 8, 11, 'pink', 'umber'), line(4, 6, 8, 6, 'ink'), line(4, 8, 7, 8, 'ink'), dot('red', 6, 3, 17, 2, 26, 5));
  wide('ExitStairs', 32, box(0, 0, 32, 32, 'ink'), ...[8, 13, 18, 23, 28].map((y, i) => [rect(2 + (4 - i), y, 28 - (4 - i) * 2, 3, ['slate', 'steel', 'steel', 'fog', 'pale'][i])]), rect(6, 1, 20, 6, 'sky'), dot('white', 9, 2, 14, 4, 20, 2, 23, 5), line(2, 7, 2, 29, 'yellow'), line(29, 7, 29, 29, 'yellow'));
  npc('OpenCase', 32, 20, box(0, 6, 32, 14, 'umber'), rect(2, 8, 28, 9, 'wine'), rect(5, 9, 7, 5, 'white'), rect(14, 10, 6, 4, 'white'), rect(23, 9, 3, 7, 'blue'), dot('ink', 6, 11, 7, 11, 15, 12));
  npc('CatLucky', 16, 20, oval(2, 5, 12, 12, 'ink'), oval(3, 6, 10, 10, 'white'), poly([[3, 8], [3, 3], [7, 6]], 'white'), poly([[12, 8], [12, 3], [8, 6]], 'white'), box(12, 1, 4, 8, 'white'), dot('ink', 6, 9, 10, 9), dot('pink', 8, 10), rect(4, 12, 8, 2, 'red'), dot('yellow', 8, 13, 8, 14), box(4, 15, 9, 5, 'red'));
}

export function ui() {
  const panel = (x, y, w, h) => [rect(x, y, w, h, 'ink'), rect(x + 4, y + 4, w - 8, h - 8, 'yellow'), rect(x + 8, y + 8, w - 16, h - 16, 'ink'), rect(x + 10, y + 10, w - 20, h - 20, 'white')].flatMap(r => tiled(r));
  // Pixelbolt's rectangles are at most twice the canvas's side: big ones are cut in pieces.
  const tiled = r => { const out = []; for (let x = 0; x < r.w; x += 500) for (let y = 0; y < r.h; y += 500) out.push({ ...r, x: r.x + x, y: r.y + y, w: Math.min(500, r.w - x), h: Math.min(500, r.h - y) }); return out; };
  const to = (n, w, h, ...ops) => save(draw(w, h, ops), `UI/${n}.png`);
  to('BWTextBox3', 1280, 144, panel(0, 0, 1280, 144));
  to('ChoiceTop', 680, 12, panel(0, 0, 680, 64)); to('ChoiceRow', 680, 40, panel(0, -12, 680, 64)); to('ChoiceBottom', 680, 12, panel(0, -52, 680, 64));
  to('MenuBoxUI', 480, 560, panel(0, 0, 480, 560));
  to('MenuBoxUI2', 617, 720, panel(80, 210, 500, 300));
  to('itemstorage_bg', 1280, 720, panel(0, 0, 1280, 720));
  to('Cursor', 8, 11, poly([[0, 0], [7, 5], [0, 10]], 'red'));
  // The title page: a corner of the station's map.
  const bar = (x, y, w, h, c) => tiled(rect(x, y, w, h, c)), stop = (x, y) => [oval(x - 13, y - 13, 26, 26, 'ink'), oval(x - 8, y - 8, 16, 16, 'white')];
  to('PaperPage', 1280, 720, bar(0, 0, 1280, 720, 'night'), bar(40, 32, 1200, 656, 'ink'), bar(44, 36, 1192, 648, 'white'), bar(60, 100, 1160, 4, 'ink'),
    bar(44, 560, 760, 14, 'red'), bar(790, 560, 14, 124, 'red'), bar(44, 600, 1192, 14, 'blue'), bar(1080, 360, 14, 254, 'green'), bar(1080, 360, 156, 14, 'green'), bar(980, 640, 256, 14, 'orange'), bar(980, 560, 14, 94, 'orange'), bar(980, 560, 114, 14, 'orange'),
    ...[[160, 567], [430, 567], [300, 607], [640, 607], [797, 607], [1087, 607], [1087, 480], [1160, 367]].map(([x, y]) => stop(x, y)),
    ...[0, 1, 2, 3, 4].map(i => bar(1106 + i * 20, 478, 12, 4, 'steel')).slice(0, 4), oval(1184, 456, 48, 48, 'ink'), oval(1188, 460, 40, 40, 'white'), oval(1198, 466, 20, 28, 'ink'), oval(1204, 472, 8, 16, 'white'));
}
