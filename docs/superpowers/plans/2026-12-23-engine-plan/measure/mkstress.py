import json, random, sys
R = sys.argv[1]
tiles = {e['id']: e for e in json.load(open(f'{R}/data/tiles.json'))['tiles']}
def rd(p): return [l.rstrip('\n').split(',') for l in open(p) if l.strip()]
g = rd(f'{R}/maps/NTUT_ground.csv'); p = rd(f'{R}/maps/NTUT_props.csv')
free = [(x, y) for y in range(len(p)) for x in range(len(p[y]))
        if y < len(g) and x < len(g[y]) and int(float(g[y][x])) in tiles and tiles[int(float(g[y][x]))].get('walkable')
        and int(float(p[y][x])) == -1 and not (abs(x-14) <= 2 and abs(y-52) <= 2)]
print('free walkable cells on NTUT:', len(free))
for n, npc in [(100, 141), (500, 141), (1000, 141), (500, 103)]:
    rnd = random.Random(1); cells = rnd.sample(free, n)
    q = [row[:] for row in p]
    for x, y in cells: q[y][x] = str(npc)
    name = f'NTUT{n}_{npc}'
    open(f'{R}/maps/{name}_props.csv', 'w').write('\n'.join(','.join(r) for r in q))
    open(f'{R}/maps/{name}_ground.csv', 'w').write(open(f'{R}/maps/NTUT_ground.csv').read())
# a map without its NPCs (NPC ids 100-199 removed)
q = [[('-1' if 100 <= int(float(c)) < 200 else c) for c in row] for row in p]
open(f'{R}/maps/NTUT0_props.csv', 'w').write('\n'.join(','.join(r) for r in q))
open(f'{R}/maps/NTUT0_ground.csv', 'w').write(open(f'{R}/maps/NTUT_ground.csv').read())
# big plain maps: one walkable tile id everywhere, no props
floor = int(float(g[52][14]))
for s in (100, 200):
    open(f'{R}/maps/BIG{s}_ground.csv', 'w').write('\n'.join(','.join([str(floor)] * s) for _ in range(s)))
    open(f'{R}/maps/BIG{s}_props.csv', 'w').write('\n'.join(','.join(['-1'] * s) for _ in range(s)))
print('floor tile', floor, tiles[floor]['texture'])
