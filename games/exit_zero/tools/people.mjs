// Everybody in the station: 16x24, four ways, three steps each. One body, dressed differently.
import { C, draw, save, mirror, rect, line, dot, box, oval, poly } from './pixelbolt.mjs';

const HEAD = {
  Down: ['....kkkkkkkk....', '...khhhhhhhhk...', '..khhllhhhhhhk..', '..khlhhhhhhhhk..', '..khhhhhhhhhhk..', '..khhshhhsshhk..',
         '..khssssssssHk..', '..kssessssessk..', '..kssessssessk..', '..kspsssssspsk..', '...ksssssssSk...', '....kkkkkkkk....'],
  Up:   ['....kkkkkkkk....', '...khhhhhhhhk...', '..khhllhhhhhhk..', '..khlhhhhhhhhk..', '..khhhhhhhhhhk..', '..khhhhhhhhhhk..',
         '..khhhhhhhhhHk..', '..khhhhhhhhhHk..', '..kshhhhhhhHSk..', '..kshhhhhhHHSk..', '...kHHHHHHHHk...', '....kkkkkkkk....'],
  Left: ['....kkkkkkkk....', '...khhhhhhhhk...', '..khhllhhhhhhk..', '..khlhhhhhhhhk..', '..khhhhhhhhhhk..', '..khshhhhhhhHk..',
         '..kssssshhhhHk..', '..ksesssshshHk..', '..ksesssssssHk..', '..kpssssssSHHk..', '...ksssssSSkk...', '....kkkkkkkk....'],
};
const BODY = {
  Down: ['...kkccwwcckk...', '..kccccwwccCCk..', '..kckcccccCkCk..', '..kckcccccCkCk..', '..kskcccccCksk..', '...kkcccccCkk...'],
  Up:   ['...kkcccccCkk...', '..kccccccccCCk..', '..kckcccccCkCk..', '..kckcccccCkCk..', '..kskcccccCksk..', '...kkcccccCkk...'],
  Left: ['.....kcwcCk.....', '....kccccCCk....', '....kcckccCk....', '....kcckccCk....', '....kcskccCk....', '....kckkcCCk....'],
};
// Moving: 0 standing (running: both feet under them), 1 and 2 the two strides, with the arms against the legs.
// The body of a stride has no arms: they are drawn over the clothes, from the row under the shoulders.
const flip = rows => rows.map(r => [...r].reverse().join(''));
const TRUNK = { Down: ['...kkccwwcckk...', '..kccccwwccCCk..', '....kcccccCk....', '....kcccccCk....', '....kcccccCk....', '....kcccccCk....'],
  Up: ['...kkcccccCkk...', '..kccccccccCCk..', '....kcccccCk....', '....kcccccCk....', '....kcccccCk....', '....kcccccCk....'],
  Left: ['.....kcwcCk.....', '....kccccCCk....', '....kcccccCk....', '....kcccccCk....', '....kcccccCk....', '....kcccCCCk....'] };
const FRONT_WALK = ['..kck......kCk..', '..kcck.....kSk..', '..kcsk......kk..', '...kssk.........', '....kk..........'];
const FRONT_RUN = ['.kcck......kCCk.', '.kcckkk.....kCk.', '..kccssk....kk..', '...kkkk.........'];
// From the side: [the far arm, behind the body], [the near arm, over it].
const ARMS = {
  walk: { front: [FRONT_WALK, flip(FRONT_WALK)],
    side: [[['...kkC..........', '..kSCk..........', '...kk...........'], ['......kcck......', '.......kcck.....', '........kcsk....', '.........kk.....']],
           [['..........Ckk...', '..........kCSk..', '...........kk...'], ['....kcck........', '...kcck.........', '..kssk..........', '...kk...........']]] },
  run: { front: [FRONT_RUN, flip(FRONT_RUN)],
    side: [[['..kSkCC.........', '..kCCCk.........', '...kkk..........'], ['......kccck.....', '.......kkcck....', '.......kssck....', '........kkk.....']],
           [['..........CCk...', '..........kCSk..', '...........kk...'], ['.....kcck.......', '.kskkcck........', '.kscccck........', '..kkkkk.........']]] },
};
const LEGS = {
  Down: [['....kttttTTk....', '....kttkkTTk....', '....kttkkTTk....', '....kbbkkbbk....', '....kkk..kkk....'],
         ['....kttttTTk....', '....kttkkTTk....', '....kbbkkTTk....', '....kkk.kbbk....', '.........kkk....'],
         ['....kttttTTk....', '....kttkkTTk....', '....kttkkbbk....', '....kbbk.kkk....', '....kkk.........']],
  Left: [['.....kttTTk.....', '.....kttTTk.....', '.....kttTTk.....', '....kbbbbbk.....', '....kkkkkkk.....'],
         ['.....kttTTk.....', '....kttkkTTk....', '...kttk..kTTk...', '..kbbk...kbbk...', '..kkkk...kkkk...'],
         ['.....kTTttk.....', '....kTTkkttk....', '...kTTk..kttk...', '..kbbk...kbbk...', '..kkkk...kkkk...']],
};
const RUN = {
  Down: [LEGS.Down[0], ['....kttttTTk....', '....kbbkkTTk....', '....kkk.kTTk....', '........kbbk....', '........kkkk....'],
         ['....kttttTTk....', '....kttkkbbk....', '....kttk.kkk....', '....kbbk........', '....kkkk........']],
  Left: [['.....kttTTk.....', '.....kttTTkk....', '....kttkTTbbk...', '....kbbk.kkk....', '....kkkk........'],
         ['....kttTTTkkk...', '..kkttkkTTTbbk..', '.kbttk..kkkbbk..', '.kbbk.....kkk...', '..kk............'],
         ['....kTTtttkkk...', '..kkTTkktttbbk..', '.kbTTk..kkkbbk..', '.kbbk.....kkk...', '..kk............']],
};
RUN.Up = RUN.Down;
LEGS.Up = LEGS.Down;
const SKIRT = { Down: ['...kttttttTTk...', '...kkkkkkkkkk...'], Left: ['....kttttTTk....', '....kkkkkkkk....'] };
SKIRT.Up = SKIRT.Down;

const front = f => f === 'Down', back = f => f === 'Up', side = f => f === 'Left';

// What makes somebody who they are. y is where the head begins (row 1 for a grown-up).
const EXTRAS = {
  long: (f, y, p) => side(f) ? [rect(9, y + 9, 5, 7, 'ink'), rect(9, y + 8, 4, 7, p.h), line(12, y + 9, 12, y + 14, p.H)]
    : back(f) ? [rect(2, y + 9, 12, 8, 'ink'), rect(3, y + 8, 10, 8, p.h), rect(4, y + 13, 9, 3, p.H), line(5, y + 9, 5, y + 13, p.l)]
    : [rect(1, y + 8, 3, 8, 'ink'), rect(12, y + 8, 3, 8, 'ink'), rect(2, y + 7, 1, 8, p.h), rect(13, y + 7, 1, 8, p.H)],
  bob: (f, y, p) => side(f) ? [rect(8, y + 9, 6, 3, 'ink'), rect(9, y + 6, 4, 5, p.h), rect(11, y + 9, 2, 2, p.H)]
    : back(f) ? [rect(2, y + 8, 12, 4, 'ink'), rect(3, y + 7, 10, 4, p.h), rect(3, y + 10, 10, 1, p.H)]
    : [rect(2, y + 6, 2, 5, p.h), rect(12, y + 6, 2, 5, p.H), line(1, y + 7, 1, y + 10, 'ink'), line(14, y + 7, 14, y + 10, 'ink'), line(2, y + 11, 3, y + 11, 'ink'), line(12, y + 11, 13, y + 11, 'ink')],
  bun: (f, y, p) => [box(side(f) ? 10 : 6, y - 1, side(f) ? 5 : 4, 4, p.h), dot(p.l, side(f) ? 11 : 7, y)],
  pony: (f, y, p) => side(f) ? [box(12, y + 3, 4, 9, p.h), dot(p.band ?? 'red', 13, y + 4, 14, y + 4)] : back(f) ? [box(6, y + 4, 4, 10, p.h), rect(7, y + 5, 2, 1, p.band ?? 'red')] : [],
  bald: (f, y, p) => back(f) ? [rect(4, y + 1, 8, 1, p.s), rect(3, y + 2, 10, 4, p.s), dot('white', 6, y + 2)]
    : side(f) ? [rect(4, y + 1, 8, 1, p.s), rect(3, y + 2, 7, 5, p.s), dot('white', 5, y + 2)]
    : [rect(4, y + 1, 8, 1, p.s), rect(3, y + 2, 10, 4, p.s), rect(4, y + 5, 8, 2, p.s), dot('white', 6, y + 2)],
  beard: (f, y, p) => front(f) ? [rect(4, y + 9, 8, 2, p.h), rect(5, y + 11, 6, 2, p.h), rect(6, y + 13, 4, 1, p.H), rect(7, y + 9, 2, 1, p.S)]
    : side(f) ? [rect(3, y + 9, 6, 2, p.h), rect(4, y + 11, 4, 2, p.h), line(5, y + 13, 6, y + 13, p.H)] : [],
  brows: (f, y, p) => front(f) ? [line(4, y + 6, 6, y + 6, p.h), line(9, y + 6, 11, y + 6, p.h)] : side(f) ? [line(3, y + 6, 5, y + 6, p.h)] : [],
  glasses: (f, y) => front(f) ? [rect(4, y + 7, 3, 2, 'ink'), rect(9, y + 7, 3, 2, 'ink'), line(7, y + 7, 8, y + 7, 'ink'), dot('glass', 5, y + 7, 10, y + 7)]
    : side(f) ? [rect(3, y + 7, 3, 2, 'ink'), dot('glass', 4, y + 7), line(6, y + 7, 9, y + 7, 'ink')] : [],
  mask: (f, y) => front(f) ? [rect(4, y + 9, 8, 2, 'white'), line(5, y + 10, 10, y + 10, 'pale'), dot('fog', 3, y + 8, 12, y + 8)]
    : side(f) ? [rect(3, y + 9, 5, 2, 'white'), line(8, y + 8, 9, y + 8, 'fog')] : [],
  cap: (f, y, p) => [rect(4, y + 1, 8, 1, p.cap), rect(3, y + 2, 10, 2, p.cap), rect(3, y + 4, 10, 1, p.trim), dot('white', 5, y + 1),
    front(f) ? [line(3, y + 5, 12, y + 5, 'ink'), dot('yellow', 7, y + 3, 8, y + 3)] : side(f) ? line(1, y + 5, 8, y + 5, 'ink') : []],
  schoolcap: (f, y) => [rect(4, y + 1, 8, 1, 'yellow'), rect(3, y + 2, 10, 3, 'yellow'), dot('white', 5, y + 2, 6, y + 1), side(f) ? rect(1, y + 5, 7, 1, 'amber') : front(f) ? rect(3, y + 5, 10, 1, 'amber') : []],
  scarfhead: (f, y, p) => [rect(4, y + 1, 8, 1, p.cap), rect(3, y + 2, 10, 3, p.cap), dot('white', 5, y + 2, 9, y + 3, 11, y + 2, 7, y + 4), back(f) && [rect(6, y + 5, 4, 3, p.cap), dot('white', 7, y + 6)]],
  beanie: (f, y, p) => [rect(4, y + 1, 8, 1, p.cap), rect(3, y + 2, 10, 3, p.cap), rect(3, y + 4, 10, 1, p.trim), rect(7, y - 1, 2, 2, p.trim)],
  phones: (f, y) => front(f) || back(f) ? [line(4, y, 11, y, 'red'), rect(1, y + 6, 2, 4, 'red'), rect(13, y + 6, 2, 4, 'red')] : [line(7, y + 1, 7, y + 5, 'red'), rect(7, y + 6, 3, 4, 'red'), dot('pink', 8, y + 7)],
  bag: (f, y, p) => back(f) ? [box(4, y + 12, 8, 7, p.pack ?? 'orange'), rect(6, y + 15, 4, 2, 'white')] : side(f) ? [box(9, y + 12, 5, 7, p.pack ?? 'orange')] : [line(5, y + 12, 5, y + 15, p.pack ?? 'orange'), line(10, y + 12, 10, y + 15, p.pack ?? 'orange')],
  vest: (f, y) => side(f) ? [rect(5, y + 13, 5, 4, 'orange'), line(5, y + 15, 9, y + 15, 'yellow')] : [rect(5, y + 12, 6, 6, 'orange'), line(5, y + 15, 10, y + 15, 'yellow'), front(f) && line(8, y + 12, 8, y + 17, 'wine')],
  apron: (f, y, p) => front(f) ? [rect(5, y + 14, 6, 6, p.apron ?? 'white'), line(6, y + 12, 6, y + 14, p.apron ?? 'white'), line(9, y + 12, 9, y + 14, p.apron ?? 'white'), rect(6, y + 16, 4, 2, 'pale')] : side(f) ? [rect(5, y + 14, 2, 6, p.apron ?? 'white')] : [line(5, y + 15, 10, y + 15, p.apron ?? 'white')],
  tie: (f, y, p) => front(f) ? [rect(7, y + 12, 2, 1, 'white'), rect(7, y + 13, 1, 4, p.tie ?? 'red'), rect(8, y + 13, 1, 3, 'wine')] : [],
  scarf: (f, y, p) => side(f) ? [rect(5, y + 11, 6, 2, p.scarf), rect(9, y + 13, 2, 3, p.scarf)] : [rect(4, y + 11, 8, 2, p.scarf), front(f) && rect(9, y + 13, 2, 4, p.scarf)],
  paint: (f, y) => !back(f) && dot('red', 6, y + 14, 9, y + 17).concat(dot('blue', 7, y + 16), dot('green', 9, y + 14, 6, y + 18)),
  camera: (f, y) => front(f) ? [box(5, y + 13, 6, 4, 'slate'), dot('glass', 7, y + 14, 8, y + 14, 7, y + 15, 8, y + 15)] : side(f) ? [box(2, y + 13, 4, 4, 'slate'), dot('glass', 2, y + 14, 2, y + 15)] : [],
  case: (f, y) => back(f) ? [box(5, y + 9, 5, 12, 'umber'), rect(6, y + 12, 1, 7, 'brown')] : side(f) ? [box(10, y + 8, 4, 12, 'umber')] : [box(11, y + 8, 3, 5, 'umber')],
  erhu: (f, y) => front(f) ? [line(4, y + 5, 4, y + 16, 'umber'), line(3, y + 6, 5, y + 6, 'umber'), line(3, y + 8, 5, y + 8, 'umber'), box(2, y + 15, 5, 5, 'brown'), dot('sand', 4, y + 17), line(3, y + 13, 12, y + 15, 'white')] : [],
};

const L = { ink: { h: '#33304e', H: '#232139', l: '#5a5882' }, brown: { h: '#8a5a3c', H: '#653c33', l: '#b98457' }, grey: { h: 'pale', H: 'fog', l: 'white' },
  auburn: { h: '#b3543a', H: '#833a37', l: '#dd8450' }, dye: { h: '#4fb5b5', H: '#2b7f93', l: '#a5e8dc' } };
const P = (hair, c, dark, t, T, extras, more = {}) => ({ ...L[hair], c, C: dark, t, T, b: 'ink', w: 'white', s: 'skin', S: 'skin2', p: 'pink', e: 'ink', extras, ...more });
export const PEOPLE = {
  Traveller: P('ink', 'yellow', 'amber', 'navy', 'plum', ['bag'], { b: 'red', pack: 'green' }),
  Lin: P('ink', 'red', 'wine', 'umber', 'umber', ['long', 'scarf'], { scarf: 'cream' }),
  Clerk: P('brown', 'green', 'pine', 'pine', 'pine', ['bun', 'scarf'], { skirt: true, scarf: 'yellow' }),
  Gu: P('grey', '#8fa0c4', 'steel', '#8fa0c4', 'steel', ['bald', 'brows', 'beard', 'paint'], { b: 'umber' }),
  Shen: P('ink', 'navy', 'night', 'navy', 'night', ['pony', 'vest'], { band: 'yellow' }),
  Tao: P('ink', 'white', 'pale', 'blue', 'navy', ['schoolcap', 'bag'], { kid: true, pack: 'red', b: 'red' }),
  Hana: P('dye', 'violet', 'plum', 'plum', 'ink', ['bob'], { skirt: true, w: 'violet' }),
  Hana_Play: P('dye', 'violet', 'plum', 'plum', 'ink', ['bob', 'erhu'], { skirt: true, w: 'violet' }),
  Ide: P('ink', 'steel', 'slate', 'steel', 'slate', ['glasses', 'tie'], {}),
  Guard: P('ink', 'blue', 'navy', 'navy', 'night', ['cap', 'tie'], { cap: 'navy', trim: 'yellow', tie: 'navy' }),
  Bao: P('grey', 'red', 'wine', 'slate', 'slate', ['scarfhead', 'apron'], { cap: 'red', p: 'pink' }),
  Kiosk: P('auburn', 'lime', 'green', 'slate', 'night', ['cap', 'apron'], { cap: 'green', trim: 'lime', apron: 'pine' }),
  Spotter: P('brown', 'sand', 'tan', 'pine', 'pine', ['glasses', 'camera', 'beanie'], { cap: 'orange', trim: 'cream' }),
  Cleaner: P('grey', 'sky', 'blue', 'blue', 'navy', ['bun', 'mask'], { w: 'sky' }),
  Student: P('ink', 'navy', 'night', 'slate', 'night', ['long', 'bag'], { skirt: true, pack: 'sky' }),
  Commuter: P('ink', 'slate', 'night', 'slate', 'night', ['tie', 'mask'], { tie: 'red' }),
  Office: P('auburn', 'pink', 'red', 'slate', 'night', ['bob'], { skirt: true }),
  Grandma: P('grey', 'plum', 'ink', 'umber', 'umber', ['bun', 'glasses', 'scarf'], { scarf: 'pink' }),
  Tourist: P('brown', 'orange', 'red', 'sand', 'tan', ['beanie', 'bag'], { cap: 'sky', trim: 'white', pack: 'violet', s: 'tanned', S: 'tanned2', p: 'tanned2' }),
  Listener: P('dye', 'white', 'pale', 'ink', 'ink', ['phones'], { h: '#f3dc8b', H: 'amber', l: 'white', w: 'red' }),
};

export function person(p, facing, step = 0, gait = 'walk') {
  const drop = p.kid ? 4 : 0, bob = gait === 'run' ? (step ? 0 : 1) : step ? 1 : 0;   // walking, the head drops in each stride; running, between them
  return draw(16, 24, parts(p, facing, step, gait, 1 + drop + bob, 13 + drop + bob, p.kid ? 20 : 19));
}
function parts(p, facing, step, gait, head, body, legs) {
  const keys = { k: 'ink', ...p }, g = (y, rows, x = 0) => ({ op: 'grid', x, y, rows, keys });
  const trunk = (step ? TRUNK : BODY)[facing], bodyRows = p.kid ? trunk.slice(0, 4) : trunk, way = gait === 'run' ? RUN : LEGS;
  const legRows = p.kid ? way[facing][step].slice(1) : way[facing][step];
  if (p.skirt) for (const k of ['t', 'T']) keys[k] = p[k];
  const legKeys = p.skirt ? { ...keys, t: p.s, T: p.S } : keys;
  const early = new Set(back(facing) ? [] : ['case']);
  const lean = gait === 'run' && side(facing) ? -1 : 0;   // running, the head goes first
  const extra = names => names.map(n => [EXTRAS[n](facing, head, p)].flat(9).filter(Boolean).map(o => WORN.has(n) || !lean ? o : shift(o, lean)));
  const arms = step ? ARMS[gait][side(facing) ? 'side' : 'front'][step - 1] : null, up = p.kid ? 1 : 2;
  const [far, near] = !arms ? [] : side(facing) ? arms : [null, arms];
  return [{ op: 'grid', x: 0, y: legs - (gait === 'run' && step ? 1 : 0), rows: legRows, keys: legKeys }, extra(p.extras.filter(n => early.has(n))), far && g(body + up, far),
    g(body, bodyRows), p.skirt && g(19, SKIRT[facing]), g(head, HEAD[facing], lean), extra(p.extras.filter(n => !early.has(n))), near && g(body + up, near)];
}
const WORN = new Set(['bag', 'vest', 'apron', 'tie', 'paint', 'camera', 'case', 'erhu']);   // on the body, not the head
const shift = (o, dx) => ({ ...o, ...(o.x !== undefined && { x: o.x + dx }), ...(o.x2 !== undefined && { x2: o.x2 + dx }), ...(o.points && { points: o.points.map(([x, y]) => [x + dx, y]) }) });

export function people() {
  for (const [name, p] of Object.entries(PEOPLE)) for (const f of ['Down', 'Up', 'Left']) for (let s = 0; s < 3; s++) {
    if (name === 'Hana_Play' && (s || f !== 'Down')) continue;
    const img = person(p, f, s), n = s ? s + 1 : '';
    if (name !== 'Traveller') {
      save(img, `npcs/${name}_${f}${n}.png`);
      if (f === 'Left') save(mirror(img), `npcs/${name}_Right${n}.png`);
      continue;
    }
    // The player: character_000-011 (standing and two steps; down, up, left, right) and run1-12, leaning.
    const put = (picture, running, way) => {
      save(picture, `player/character_${String(way * 3 + s).padStart(3, '0')}.png`);
      save(running, `player/run${way * 3 + s + 1}.png`);
    };
    const run = person(p, f, s, 'run');
    put(img, run, { Down: 0, Up: 1, Left: 2 }[f]);
    if (f === 'Left') put(mirror(img), mirror(run), 3);
  }
  // Mr. Ide asleep on his bench, with a case that isn't his.
  save(draw(48, 28, [
    box(0, 12, 48, 6, 'fog'), box(0, 19, 48, 5, 'pale'), rect(3, 24, 3, 4, 'slate'), rect(42, 24, 3, 4, 'slate'),
    { op: 'grid', x: 14, y: 0, rows: HEAD.Down.map((r, i) => i === 7 ? r.replaceAll('e', 's') : r), keys: { k: 'ink', ...PEOPLE.Ide } },
    dot('ink', 17, 8, 18, 8, 19, 8, 24, 8, 25, 8, 26, 8), { op: 'grid', x: 14, y: 12, rows: BODY.Down, keys: { k: 'ink', ...PEOPLE.Ide } },
    rect(21, 12, 2, 5, 'red'), box(18, 18, 8, 6, 'slate'), rect(19, 23, 2, 4, 'ink'), rect(23, 23, 2, 4, 'ink'),
    box(33, 3, 7, 21, 'umber'), box(34, 1, 5, 4, 'umber'), rect(35, 7, 1, 13, 'brown'), dot('yellow', 38, 9, 38, 15),
    dot('white', 29, 4, 30, 4, 30, 5, 29, 6, 30, 6)]), 'npcs/IdeAsleep_Down.png');
}
