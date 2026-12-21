import sys; sys.stdout.reconfigure(encoding="utf-8")
# Lists every image the game uses, with its size and the maps it appears on.
# Run from the repo root: python tools/art_inventory.py  (needs Pillow). Output goes into docs/ART.md.
import json, os, re, glob, sys, collections
from PIL import Image
R = 'Resources'
def load(f): return json.load(open(f'{R}/data/{f}', encoding='utf-8'))
def csv(f): return [[int(c) for c in l.split(',') if c.strip()] for l in open(f).read().splitlines() if l.strip()]
maps = sorted(os.path.basename(p)[:-len("_ground.csv")] for p in glob.glob(f'{R}/maps/*_ground.csv'))
used_on = collections.defaultdict(set)   # (layer, id) -> maps
for m in maps:
    for c in {c for r in csv(f'{R}/maps/{m}_ground.csv') for c in r}: used_on[('g', c)].add(m)
    pf = f'{R}/maps/{m}_props.csv'
    if os.path.exists(pf):
        for c in {c for r in csv(pf) for c in r}: used_on[('p', c)].add(m)
rows = []   # (group, file, size, maps, note)
def add(group, path, ids_maps, note=''):
    full = f'{R}/{path}'
    if not os.path.exists(full): return
    w, h = Image.open(full).size
    rows.append((group, path, f'{w}×{h}', ', '.join(sorted(ids_maps)) or '—', note))
for t in load('tiles.json')['tiles']:
    if t['texture']: add('Ground tiles', f"tiles/{t['texture']}", used_on[('g', t['id'])])
for p in load('props.json')['props']:
    for tex in p['textures']: add('Props', f'props/{tex}', used_on[('p', p['id'])], p.get('comment', ''))
for n in load('npcs.json')['npcs']:
    for f in sorted(glob.glob(f"{R}/npcs/{n['texture']}_*.png")):
        add('NPCs', f[len(R)+1:].replace('\\', '/'), used_on[('p', n['id'])], f"NPC {n['id']}")
for f in sorted(glob.glob(f'{R}/player/*.png')): add('Player', f[len(R)+1:].replace('\\', '/'), {'all'})
for i in load('items.json')['items']: add('Items', f"items/{i['texture']}", used_on[('p', i['id'])], i['name'])
code = ' '.join(open(f, encoding='utf-8', errors='ignore').read() for f in glob.glob('engine/src/*.cpp') + glob.glob('games/detective/*.cpp'))
for f in sorted(set(re.findall(r'UI/[\w./-]+\.png', code))): add('Screens (UI)', f, {'—'})
# one row per file (an NPC sprite can be shared)
seen = {}
for r in rows:
    if r[1] in seen:
        g, f, s, m, n = seen[r[1]]
        seen[r[1]] = (g, f, s, ', '.join(sorted(set((m + ', ' + r[3]).split(', ')) - {'—'})) or '—', ', '.join(x for x in dict.fromkeys((n + ', ' + r[4]).split(', ')) if x))
    else: seen[r[1]] = r
POKE = re.compile(r'poke|oak|pikachu|squirtle|snorlax|gym|ball|mart|center', re.I)
out = []
for group in ('Player', 'NPCs', 'Ground tiles', 'Props', 'Items', 'Screens (UI)'):
    items = [r for r in seen.values() if r[0] == group]
    if not items: continue
    out.append(f'\n### {group} ({len(items)})\n\n| File | Size (px) | Used on | Note |\n| --- | --- | --- | --- |')
    for _, f, s, m, n in sorted(items, key=lambda r: r[1].lower()):
        flag = ' **(Pokémon-specific: replace first)**' if POKE.search(f) else ''
        out.append(f'| `{f}`{flag} | {s} | {m} | {n} |')
print('\n'.join(out))
print(f'\n_{len(seen)} images in use._', file=sys.stderr)
