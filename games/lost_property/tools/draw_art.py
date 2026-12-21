"""Draws every picture of Lost Property, and its music, into ../Resources.

    python games/lost_property/tools/draw_art.py      (needs Pillow)

The rule of the look: the world is blue and gray, and the five lost things are
the only colour in it. Whoever is given one wears its colour, which is why each
person is drawn six times (npcs.json "looks").
"""
import math
import os
import random
import struct
import wave

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources")
INK, NAVY, SLATE, STEEL, FOG, PALE, PAPER = "#10131f", "#1c2238", "#2f3a56", "#4f6083", "#8296b4", "#b9c7d9", "#e4ebf2"
# thing: main colour, shade, light
THINGS = {
    "Shadow": ("#7d55d6", "#51329a", "#b294f0"),
    "Afternoon": ("#f2b33d", "#c17a1f", "#ffe08a"),
    "Apology": ("#dc4a3f", "#9a2b30", "#f58b78"),
    "Laugh": ("#f07ba8", "#b84a7e", "#ffb7d0"),
    "Name": ("#3fc08a", "#24805f", "#96ecc2"),
}


def rgb(c):
    return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) + (255,)


def new(w, h, fill=None):
    return Image.new("RGBA", (w, h), rgb(fill) if fill else (0, 0, 0, 0))


def save(img, path):
    path = os.path.join(OUT, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)


def rows(text, colours):
    lines = [line for line in text.split("\n") if line]
    img = new(max(map(len, lines)), len(lines))
    for y, line in enumerate(lines):
        for x, c in enumerate(line):
            if c != ".":
                img.putpixel((x, y), rgb(colours[c]))
    return img


# ---- people: 16x24. h H hair or hat, s S skin, e eye, c C coat, w trim, b boots, k outline ----

FRONT = """
................
................
.....kkkkkk.....
....khhhhhhk....
...khhhhhhhhk...
...khhhhhhhHk...
...khhhhhhhHk...
...khssssssHk...
...ksssssssSk...
...ksesssseSk...
...ksesssseSk...
...kssssssSSk...
....kssssSSk....
...kkcwwwwCkk...
..kccccccccCCk..
..kckccwcccCCk..
..kckcccccCkCk..
..kckccwccCkCk..
..kskcccccCkSk..
...kkccwccCkk...
....kcccccCk....
....kbbkkbbk....
....kbbkkbbk....
....kkk..kkk....
"""
BACK = """
................
................
.....kkkkkk.....
....khhhhhhk....
...khhhhhhhhk...
...khhhhhhhHk...
...khhhhhhhHk...
...khhhhhhhHk...
...khhhhhhHHk...
...khhhhhhHHk...
...khhhhhhHHk...
...kshhhhHHSk...
....kssssSSk....
...kkccccCCkk...
..kccccccccCCk..
..kckcccccCCCk..
..kckcccccCkCk..
..kckcccccCkCk..
..kskcccccCkSk..
...kkcccccCkk...
....kcccccCk....
....kbbkkbbk....
....kbbkkbbk....
....kkk..kkk....
"""
LEFT = """
................
................
.....kkkkkk.....
....khhhhhhk....
...khhhhhhhhk...
...khhhhhhhHk...
...khhhhhhhHk...
...kssshhhhHk...
...ksssshhhHk...
...kessssshHk...
...kesssssSk....
...ksssssSSk....
....ksssSSk.....
....kwccCCk.....
....kccccCCk....
....kcckccCk....
....kcckccCk....
....kcckccCk....
....ksskccCk....
....kkkcccCk....
....kccccCCk....
.....kbbbbk.....
.....kbbbbk.....
.....kkkkkk.....
"""


def person(kind, facing, coat, shade, step=0):
    look = {
        "Clerk": dict(h=SLATE, H=NAVY, w=PAPER),
        "Stationmaster": dict(h=STEEL, H=SLATE, w=PAPER),
        "Boy": dict(h=FOG, H=STEEL, w=PALE),
        "Cellist": dict(h=NAVY, H=INK, w=PALE),
        "OldMan": dict(h=PAPER, H=PALE, w=FOG),
    }[kind]
    colours = dict(k=INK, s=PALE, S=FOG, e=INK, c=coat, C=shade, b=SLATE, **look)
    img = rows({"Down": FRONT, "Up": BACK, "Left": LEFT}[facing], colours)
    d = ImageDraw.Draw(img)
    front, back, left = facing == "Down", facing == "Up", facing == "Left"
    if kind in ("Clerk", "Stationmaster"):   # a uniform cap: a pale band, a dark peak
        d.rectangle([4, 5, 11, 5], fill=rgb(PALE if kind == "Stationmaster" else FOG))
        if front:
            d.rectangle([4, 6, 11, 6], fill=rgb(INK))
        if left:
            d.rectangle([1, 6, 7, 6], fill=rgb(INK))
    if kind == "Stationmaster":
        d.rectangle([5, 1, 10, 1], fill=rgb(INK))
        d.rectangle([5, 2, 10, 2], fill=rgb(STEEL))
        if back:
            d.rectangle([6, 8, 9, 10], fill=rgb(PALE))   # gray hair, pinned up
    if kind == "Cellist":   # long hair, a long dress
        for x, top in ((3, 11), (12, 11)) if not left else ((11, 10), (12, 11)):
            d.line([x, top, x, 16], fill=rgb(NAVY))
        if back:
            d.rectangle([4, 11, 11, 16], fill=rgb(NAVY))
        d.rectangle([4, 20, 11, 22], fill=rgb(coat))
        d.rectangle([9, 20, 11, 22], fill=rgb(shade))
        d.rectangle([3, 21, 3, 22], fill=rgb(INK))
        d.rectangle([12, 21, 12, 22], fill=rgb(INK))
        d.line([4, 23, 11, 23], fill=rgb(INK))
    if kind == "OldMan":   # bald on top, and a scarf
        d.rectangle([5, 3, 10, 3], fill=rgb(PALE))
        d.rectangle([4, 4, 11, 5], fill=rgb(PALE))
        if not back:
            d.rectangle([5, 6, 10, 6], fill=rgb(PALE))
        d.rectangle([4, 13, 11, 13] if not left else [5, 13, 9, 13], fill=rgb(FOG))
        if front:
            d.rectangle([5, 14, 6, 17], fill=rgb(FOG))
            d.line([5, 11, 9, 11], fill=rgb(PAPER))   # moustache
    if step:   # one foot lifted
        if left:
            d.rectangle([5, 21, 10, 23], fill=(0, 0, 0, 0))
            a, b = ((4, 21), (8, 21)) if step == 1 else ((5, 21), (7, 21))
            for x, y in (a, b):
                d.rectangle([x, y, x + 3, y + 2], fill=rgb(INK))
                d.rectangle([x + 1, y, x + 2, y + 1], fill=rgb(SLATE))
        else:
            x = 4 if step == 1 else 8
            d.rectangle([x, 22, x + 3, 23], fill=(0, 0, 0, 0))
            d.line([x + (0 if step == 1 else 1), 22, x + (2 if step == 1 else 3), 22], fill=rgb(INK))
    if kind == "Boy":   # shorter: less coat, everything lower
        head, legs = img.crop((0, 0, 16, 16)), img.crop((0, 19, 16, 24))
        img = new(16, 24)
        img.paste(head, (0, 3))
        img.paste(legs, (0, 19))
        d = ImageDraw.Draw(img)
        if not back:   # hair that won't lie down
            for x, y in ((5, 4), (9, 4), (10, 3)):
                d.point((x, y), fill=rgb(FOG))
    return img


def people():
    for kind in ("Stationmaster", "Boy", "Cellist", "OldMan"):
        plain = {"Stationmaster": (SLATE, NAVY), "Boy": (STEEL, SLATE), "Cellist": (SLATE, NAVY), "OldMan": (STEEL, SLATE)}[kind]
        for look, (coat, shade) in [("", plain)] + [("_" + k, v[:2]) for k, v in THINGS.items()]:
            for facing in ("Down", "Up", "Left"):
                img = person(kind, facing, coat, shade)
                save(img, f"npcs/{kind}{look}_{facing}.png")
                if facing == "Left":
                    save(img.transpose(Image.FLIP_LEFT_RIGHT), f"npcs/{kind}{look}_Right.png")
    # The clerk: the engine's player, character_000-011 (three frames each: down, up, left, right) and run1-12.
    for i, facing in enumerate(("Down", "Up", "Left", "Right")):
        for step in range(3):
            img = person("Clerk", "Left" if facing == "Right" else facing, STEEL, SLATE, step)
            if facing == "Right":
                img = img.transpose(Image.FLIP_LEFT_RIGHT)
            save(img, f"player/character_{i * 3 + step:03}.png")
            run = new(16, 24)
            run.paste(img, (0, 1 if step == 0 else 0))
            save(run, f"player/run{i * 3 + step + 1}.png")


# ---- the five things: 16x16, lying on a map; ten times as big at the end ----

def things():
    def draw(name, text):
        main, shade, light = THINGS[name]
        save(rows(text, dict(k=INK, m=main, d=shade, l=light, p=PAPER, f=FOG, g=PALE)), f"props/{name}.png")
    draw("Shadow", """
................
.....kkk........
....kmmmk.......
....kmmmk.......
...kkmmmkk......
..kmmmmmmmk.....
.kmmmmmmmmmk....
.kmmkmmmmkmmk...
.kmdkmmmmdkdk...
..kk.kmmmdk.k...
......kmmddk....
......kmdkddk...
.......kddkddk..
........kddkddk.
.........kdkkdk.
..........k..k..
""")
    draw("Afternoon", """
................
....kkkkkkkk....
...kggggggggk...
...kfgfgfgffk...
....kkkkkkkk....
...kllllllmmk...
..kllpllllmmmk..
..klppllmmmmdk..
..klplllmllmdk..
..kllllmllllmk..
..kllmmllllmdk..
..kmmmmmllmmdk..
..kmmmmmmmmddk..
..kdmmmmmmdddk..
...kddddddddk...
....kkkkkkkk....
""")
    draw("Apology", """
................
................
................
.kkkkkkkkkkkkkk.
.kpkppppppppkpk.
.kppkppppppkppk.
.kpppkppppkpppk.
.kppppkmmkppppk.
.kpppkmlmmkpppk.
.kppppmmmdppppk.
.kppppkmdkppppk.
.kppppppppppppk.
.kggggggggggggk.
.kkkkkkkkkkkkkk.
................
................
""")
    draw("Laugh", """
................
................
...kkkkkkkkkk...
..kllllllllmmk..
.kllmmmmmmmmmdk.
.kkkkkkkkkkkkkk.
.klmmmmmmmmmmdk.
.klmkmmmmmmkmdk.
.klmkmmmmmmkmdk.
.klmmmmmmmmmmdk.
.klmkmmmmmmkmdk.
.klmmkkkkkkmmdk.
.klmmmppppmmmdk.
.kmmmmmmmmmmddk.
..kddddddddddk..
...kkkkkkkkkk...
""")
    draw("Name", """
................
.kk.............
k..k............
.k..k...........
..k.kkkk........
...kkmmmk.......
...kmkkmmk......
...kmkkmmmk.....
...kmmmmmmmk....
....kmppmmmmk...
.....kmppmmmmk..
......kmppmmmdk.
.......kmmpmddk.
........kmmddk..
.........kddk...
..........kk....
""")


# ---- the ground ----

def tiles():
    rng = random.Random(1156)

    def speckle(img, colour, n):
        for _ in range(n):
            img.putpixel((rng.randrange(16), rng.randrange(16)), rgb(colour))
        return img

    def tile(name, base, paint):
        img = new(16, 16, base)
        paint(ImageDraw.Draw(img), img)
        save(img, f"tiles/{name}.png")

    def boards(d, img):
        for y in (3, 7, 11, 15):
            d.line([0, y, 15, y], fill=rgb(NAVY))
        for x, y in ((4, 0), (12, 8)):
            d.line([x, y, x, y + 3], fill=rgb(NAVY))
        d.line([6, 5, 10, 5], fill=rgb("#37425f"))
        d.line([1, 13, 5, 13], fill=rgb("#37425f"))
    tile("Boards", SLATE, boards)

    def wall_top(d, img):
        for x in range(0, 16, 4):
            d.line([x, 0, x, 15], fill=rgb("#566890"))
        d.line([0, 0, 15, 0], fill=rgb(INK))
        d.line([0, 1, 15, 1], fill=rgb(FOG))
    tile("WallTop", STEEL, wall_top)

    def wall_low(d, img):
        for x in range(0, 16, 4):
            d.line([x, 0, x, 6], fill=rgb("#566890"))
        d.rectangle([0, 7, 15, 15], fill=rgb(SLATE))
        d.line([0, 7, 15, 7], fill=rgb(FOG))
        for x in (0, 8):
            d.rectangle([x + 1, 9, x + 6, 13], outline=rgb(NAVY))
        d.line([0, 15, 15, 15], fill=rgb(INK))
    tile("WallLow", STEEL, wall_low)

    def wall_window(d, img):
        wall_low(d, img)
        d.rectangle([2, 0, 13, 8], fill=rgb(INK), outline=rgb(PALE))
        d.line([8, 0, 8, 8], fill=rgb(PALE))
        for p in ((4, 2), (11, 4), (5, 6)):
            d.point(p, fill=rgb(PAPER))
    tile("WallWindow", STEEL, wall_window)

    def doorway(d, img):
        d.rectangle([0, 0, 15, 15], fill=rgb(INK))
        d.rectangle([0, 0, 1, 15], fill=rgb(FOG))
        d.rectangle([14, 0, 15, 15], fill=rgb(FOG))
        for y in range(8, 16):   # light coming through from the other side
            for x in range(2, 14):
                if (x + y) % 2 == 0 or y > 12:
                    d.point((x, y), fill=rgb(SLATE if y < 13 else STEEL))
    tile("Doorway", INK, doorway)

    def checker(d, img):
        d.rectangle([0, 0, 7, 7], fill=rgb("#3a4767"))
        d.rectangle([8, 8, 15, 15], fill=rgb("#3a4767"))
        speckle(img, "#26304a", 5)
    tile("Checker", SLATE, checker)

    def slab(d, img):
        d.line([0, 15, 15, 15], fill=rgb(SLATE))
        d.line([15, 0, 15, 15], fill=rgb(SLATE))
        speckle(img, "#46567a", 9)
        speckle(img, "#596b90", 5)
    tile("Slab", STEEL, slab)

    def edge(d, img):
        slab(d, img)
        d.rectangle([0, 4, 15, 6], fill=rgb(PALE))
        d.rectangle([0, 12, 15, 15], fill=rgb(NAVY))
        d.line([0, 11, 15, 11], fill=rgb(FOG))
    tile("Edge", STEEL, edge)

    def track(d, img):
        speckle(img, SLATE, 26)
        speckle(img, INK, 18)
        d.rectangle([2, 0, 5, 15], fill=rgb("#262d45"))
        d.rectangle([10, 0, 13, 15], fill=rgb("#262d45"))
        d.line([0, 7, 15, 7], fill=rgb(FOG))
        d.line([0, 8, 15, 8], fill=rgb(INK))
    tile("Track", NAVY, track)

    def carriage_top(d, img):
        d.line([0, 0, 15, 0], fill=rgb(INK))
        d.rectangle([0, 11, 15, 12], fill=rgb(FOG))      # the luggage rack
        for x in range(0, 16, 4):
            d.line([x, 12, x, 15], fill=rgb(FOG))
    tile("CarriageTop", SLATE, carriage_top)

    def carriage_window(d, img):
        d.rectangle([1, 1, 14, 10], fill=rgb(INK), outline=rgb(PALE))
        d.line([3, 8, 8, 3], fill=rgb(NAVY))
        d.line([0, 15, 15, 15], fill=rgb(INK))
    tile("CarriageWindow", SLATE, carriage_window)
    tile("CarriageFloor", "#26304a", lambda d, img: [d.line([x, 0, x, 15], fill=rgb(NAVY)) for x in (3, 7, 11, 15)])
    tile("Night", "#141a2c", lambda d, img: [d.line([x, y, x, y + 2], fill=rgb(NAVY)) for x, y in ((3, 2), (4, 3), (10, 8), (11, 7), (6, 12), (14, 1))])

    def brick(d, img):
        for y in range(0, 16, 4):
            d.line([0, y + 3, 15, y + 3], fill=rgb(NAVY))
            for x in range(0 if y % 8 else 4, 16, 8):
                d.line([x, y, x, y + 2], fill=rgb(NAVY))
    tile("BrickLow", "#36435f", lambda d, img: (brick(d, img), d.line([0, 15, 15, 15], fill=rgb(INK))))
    tile("BrickTop", "#36435f", lambda d, img: (brick(d, img), d.rectangle([0, 0, 15, 2], fill=rgb(STEEL)), d.line([0, 3, 15, 3], fill=rgb(INK))))

    def brick_window(d, img):   # somebody's in: it is lit
        brick(d, img)
        d.rectangle([2, 1, 13, 12], fill=rgb(PALE), outline=rgb(INK))
        d.rectangle([3, 2, 12, 5], fill=rgb(PAPER))
        d.line([8, 2, 8, 12], fill=rgb(INK))
        d.line([2, 13, 13, 13], fill=rgb(FOG))
    tile("BrickWindow", "#36435f", brick_window)


# ---- furniture ----

def props():
    def prop(name, w, h, paint):
        img = new(w, h)
        paint(ImageDraw.Draw(img), img)
        save(img, f"props/{name}.png")

    def box(d, xy, fill, line=INK):
        d.rectangle(xy, fill=rgb(fill), outline=rgb(line))

    def shelf(d, img):
        box(d, [0, 0, 47, 31], SLATE)
        rng = random.Random(4)
        for y in (2, 12, 22):
            d.rectangle([2, y, 45, y + 7], fill=rgb(INK))
            x = 3
            while x < 41:
                w, h = rng.randrange(2, 6), rng.randrange(3, 8)
                d.rectangle([x, y + 8 - h, x + w - 1, y + 7], fill=rgb(rng.choice((STEEL, FOG, "#66789c", PALE))))
                x += w + rng.randrange(1, 3)
            d.line([1, y + 8, 46, y + 8], fill=rgb(FOG))
    prop("Shelf", 48, 32, shelf)

    def desk(d, right):
        box(d, [0, 9, 15, 23], STEEL)
        d.rectangle([0, 9, 15, 12], fill=rgb(FOG), outline=rgb(INK))
        d.line([15, 10, 15, 22] if not right else [0, 10, 0, 22], fill=rgb(STEEL))
        box(d, [3, 15, 12, 20], SLATE)
        d.line([6, 17, 9, 17], fill=rgb(PALE))

    def phone(d, img):
        desk(d, False)
        d.rectangle([4, 5, 11, 10], fill=rgb(NAVY), outline=rgb(INK))
        d.rectangle([2, 3, 13, 4], fill=rgb(INK))
        d.point([(3, 5), (12, 5)], fill=rgb(INK))
        d.rectangle([7, 7, 8, 8], fill=rgb(PALE))
    prop("DeskPhone", 16, 24, phone)

    def book(d, img):
        desk(d, True)
        d.polygon([(2, 7), (7, 6), (13, 7), (13, 11), (7, 10), (2, 11)], fill=rgb(PAPER), outline=rgb(INK))
        d.line([7, 6, 7, 10], fill=rgb(INK))
        d.line([9, 8, 11, 8], fill=rgb(FOG))
    prop("DeskBook", 16, 24, book)

    def office_lamp(d, img):
        d.polygon([(4, 1), (11, 1), (14, 9), (1, 9)], fill=rgb(PAPER), outline=rgb(INK))
        d.line([3, 8, 12, 8], fill=rgb(PALE))
        d.rectangle([7, 10, 8, 28], fill=rgb(FOG))
        d.ellipse([3, 27, 12, 31], fill=rgb(SLATE), outline=rgb(INK))
    prop("OfficeLamp", 16, 32, office_lamp)

    def calendar(d, img):
        box(d, [3, 2, 12, 13], PAPER)
        d.rectangle([4, 3, 11, 4], fill=rgb(STEEL))
        for y in (7, 9, 11):
            for x in (5, 7, 9):
                d.point((x, y), fill=rgb(FOG))
    prop("Calendar", 16, 16, calendar)

    def mirror(d, img):
        d.ellipse([3, 1, 12, 14], fill=rgb(FOG), outline=rgb(INK))
        d.line([5, 9, 9, 4], fill=rgb(PAPER))
        d.line([7, 11, 10, 7], fill=rgb(PALE))
    prop("Mirror", 16, 16, mirror)

    def clock(d, img):
        d.ellipse([2, 1, 13, 12], fill=rgb(PAPER), outline=rgb(INK))
        d.line([7, 6, 7, 3], fill=rgb(INK))      # four minutes to midnight
        d.line([7, 6, 6, 3], fill=rgb(INK))
        d.point([(7, 11), (3, 6), (11, 6)], fill=rgb(STEEL))
    prop("Clock", 16, 16, clock)

    def letter_box(d, img):
        box(d, [2, 1, 13, 14], NAVY, INK)
        d.rectangle([3, 2, 12, 3], fill=rgb(STEEL))
        d.rectangle([4, 6, 11, 7], fill=rgb(PAPER))
        d.line([5, 10, 10, 10], fill=rgb(FOG))
        d.line([5, 12, 8, 12], fill=rgb(FOG))
    prop("LetterBox", 16, 16, letter_box)

    def poster(d, img):
        box(d, [2, 0, 13, 13], PALE)
        d.rectangle([3, 1, 12, 5], fill=rgb(FOG))
        d.ellipse([8, 2, 10, 4], fill=rgb(PAPER))
        d.line([3, 6, 12, 8], fill=rgb(STEEL))
        for x, y in ((4, 14), (6, 15), (9, 14), (11, 15), (7, 14)):
            d.point((x, y), fill=rgb(PALE))
    prop("Poster", 16, 16, poster)

    def bench(d, img):
        box(d, [0, 0, 47, 6], STEEL)
        d.line([1, 3, 46, 3], fill=rgb(SLATE))
        box(d, [0, 9, 47, 14], FOG)
        d.line([1, 11, 46, 11], fill=rgb(STEEL))
        for x in (2, 22, 42):
            d.rectangle([x, 6, x + 2, 19], fill=rgb(NAVY))
    prop("Bench", 48, 20, bench)

    def fern(d, img):
        for x, y in ((1, 6), (3, 2), (7, 0), (11, 2), (14, 6), (2, 10), (13, 10)):
            d.line([7, 13, x, y], fill=rgb(STEEL), width=2)
            d.line([7, 13, x, y], fill=rgb(FOG))
        d.polygon([(3, 14), (12, 14), (11, 23), (4, 23)], fill=rgb(SLATE), outline=rgb(INK))
        d.line([4, 16, 11, 16], fill=rgb(FOG))
    prop("Fern", 16, 24, fern)

    def platform_lamp(d, img):
        d.rectangle([7, 9, 8, 44], fill=rgb(SLATE), outline=rgb(INK))
        d.polygon([(4, 3), (11, 3), (13, 9), (2, 9)], fill=rgb(PAPER), outline=rgb(INK))
        d.polygon([(5, 1), (10, 1), (12, 3), (3, 3)], fill=rgb(NAVY), outline=rgb(INK))
        d.rectangle([5, 43, 10, 47], fill=rgb(NAVY), outline=rgb(INK))
    prop("PlatformLamp", 16, 48, platform_lamp)

    def light_pool(d, img):   # brighter towards the middle, in steps
        for y in range(48):
            for x in range(96):
                r = math.hypot((x - 47.5) / 48, (y - 23.5) / 24)
                a = 78 if r < 0.45 else 48 if r < 0.72 else 22 if r < 1 else 0
                if a:
                    img.putpixel((x, y), rgb(PAPER)[:3] + (a,))
    prop("LightPool", 96, 48, light_pool)

    def cello_case(d, img):
        d.ellipse([3, 11, 14, 27], fill=rgb(INK))
        d.ellipse([4, 4, 13, 14], fill=rgb(INK))
        d.rectangle([7, 0, 10, 8], fill=rgb(INK))
        d.ellipse([5, 13, 12, 25], fill=rgb(STEEL))
        d.ellipse([6, 6, 11, 13], fill=rgb(STEEL))
        d.rectangle([8, 2, 9, 8], fill=rgb(STEEL))
        d.line([8, 15, 8, 23], fill=rgb(FOG))
    prop("CelloCase", 16, 28, cello_case)

    def suitcase(d, img):
        box(d, [1, 4, 14, 15], STEEL)
        d.rectangle([5, 1, 10, 4], outline=rgb(INK))
        d.rectangle([3, 5, 4, 14], fill=rgb(FOG))
        d.rectangle([11, 5, 12, 14], fill=rgb(FOG))
        d.rectangle([7, 8, 8, 9], fill=rgb(PALE))
    prop("Suitcase", 16, 16, suitcase)

    def old_carriage(d, img):
        d.rectangle([0, 4, 95, 33], fill=rgb(SLATE), outline=rgb(INK))
        d.rectangle([2, 0, 93, 5], fill=rgb(STEEL), outline=rgb(INK))
        d.line([1, 22, 94, 22], fill=rgb(FOG))
        for x in (5, 19, 52, 66, 80):
            box(d, [x, 9, x + 9, 18], INK, FOG)
        box(d, [33, 8, 46, 39], INK, FOG)              # the door, on the third cell
        for x in (10, 24, 60, 78):
            d.ellipse([x, 30, x + 9, 39], fill=rgb(NAVY), outline=rgb(INK))
        for x, y in ((8, 26), (55, 28), (70, 25), (88, 30), (20, 29)):
            d.line([x, y, x + 3, y + 1], fill=rgb(STEEL))   # paint coming off
    prop("OldCarriage", 96, 40, old_carriage)

    def seat(d, img):
        box(d, [1, 0, 14, 11], STEEL)
        d.rectangle([3, 2, 12, 4], fill=rgb(PALE))
        box(d, [1, 11, 14, 17], FOG)
        d.rectangle([2, 18, 3, 19], fill=rgb(INK))
        d.rectangle([12, 18, 13, 19], fill=rgb(INK))
    prop("Seat", 16, 20, seat)

    # Two "people" who aren't: the train, once everybody is served, and the chain across the carriage step.
    train = new(320, 48)
    d = ImageDraw.Draw(train)
    for car in range(2):
        x0 = car * 160
        d.rectangle([x0 + 1, 3, x0 + 158, 40], fill=rgb(NAVY), outline=rgb(INK))
        d.rectangle([x0 + 3, 0, x0 + 156, 4], fill=rgb(STEEL), outline=rgb(INK))
        d.line([x0 + 2, 29, x0 + 157, 29], fill=rgb(FOG))
        for x in range(x0 + 8, x0 + 150, 18):
            box(d, [x, 9, x + 12, 22], PAPER)
            d.rectangle([x + 1, 18, x + 11, 21], fill=rgb(PALE))
        for x in range(x0 + 10, x0 + 150, 26):
            d.ellipse([x, 36, x + 11, 47], fill=rgb(SLATE), outline=rgb(INK))
    d.rectangle([150, 6, 169, 45], fill=rgb(PAPER), outline=rgb(INK))        # the open doors, in the middle
    d.rectangle([146, 6, 150, 41], fill=rgb(STEEL), outline=rgb(INK))
    d.rectangle([169, 6, 173, 41], fill=rgb(STEEL), outline=rgb(INK))
    d.rectangle([152, 42, 167, 45], fill=rgb(FOG))
    save(train, "npcs/Train_Down.png")
    chain = new(16, 16)
    d = ImageDraw.Draw(chain)
    d.rectangle([0, 3, 1, 14], fill=rgb(FOG), outline=rgb(INK))
    d.rectangle([14, 3, 15, 14], fill=rgb(FOG), outline=rgb(INK))
    for x, y in zip(range(2, 14, 2), (6, 8, 9, 9, 8, 6)):
        d.rectangle([x, y, x + 1, y + 1], fill=rgb(PAPER))
    d.rectangle([6, 10, 9, 13], fill=rgb(PALE), outline=rgb(INK))
    save(chain, "npcs/Chain_Down.png")


# ---- boxes and pages: the engine's names and sizes ----

def ui():
    frame = [INK, FOG, STEEL]   # from the outside in, 3 px each

    def panel(w, h):
        img = new(w, h, PAPER)
        d = ImageDraw.Draw(img)
        for i in range(9):
            d.rectangle([i, i, w - 1 - i, h - 1 - i], outline=rgb(frame[i // 3]))
        return img
    save(panel(1280, 144), "UI/BWTextBox3.png")
    whole = panel(680, 64)
    save(whole.crop((0, 0, 680, 12)), "UI/ChoiceTop.png")
    save(whole.crop((0, 12, 680, 52)), "UI/ChoiceRow.png")
    save(whole.crop((0, 52, 680, 64)), "UI/ChoiceBottom.png")
    save(panel(480, 560), "UI/MenuBoxUI.png")
    menu = new(617, 720)
    menu.paste(panel(500, 300), (80, 210))   # the engine writes the entries here
    save(menu, "UI/MenuBoxUI2.png")
    save(panel(1280, 720), "UI/itemstorage_bg.png")
    cursor = new(8, 11)
    ImageDraw.Draw(cursor).polygon([(0, 0), (7, 5), (0, 10)], fill=rgb(SLATE))
    save(cursor, "UI/Cursor.png")

    page = new(1280, 720, INK)
    d = ImageDraw.Draw(page)
    rng = random.Random(56)
    for _ in range(260):   # rain on the window behind the desk
        x, y, n = rng.randrange(1280), rng.randrange(720), rng.randrange(8, 40)
        d.line([x, y, x - n // 4, y + n], fill=rgb(NAVY), width=2)
    d.rectangle([50, 42, 1250, 698], fill=rgb("#0a0c14"))
    d.rectangle([40, 32, 1240, 688], fill=rgb(PAPER), outline=rgb(STEEL), width=3)
    for y in range(124, 640, 40):
        d.line([60, y, 1220, y], fill=rgb("#d3deea"), width=2)
    d.rectangle([60, 100, 1220, 103], fill=rgb(STEEL))
    for y in range(56, 680, 32):   # torn along the holes, like a ticket
        d.ellipse([33, y, 47, y + 14], fill=rgb(INK))
        d.ellipse([1233, y, 1247, y + 14], fill=rgb(INK))
    save(page, "UI/PaperPage.png")

    window = new(360, 420)
    d = ImageDraw.Draw(window)
    d.rounded_rectangle([0, 0, 359, 419], 36, fill=rgb(INK))
    d.rounded_rectangle([8, 8, 351, 411], 30, fill=rgb(STEEL))
    d.rounded_rectangle([24, 24, 335, 395], 18, fill=rgb(INK))
    d.rounded_rectangle([30, 30, 329, 389], 14, fill=rgb(PALE))
    d.rectangle([30, 44, 329, 48], fill=rgb(FOG))
    d.rectangle([30, 340, 329, 376], fill=rgb(FOG))
    d.rectangle([30, 340, 329, 344], fill=rgb(STEEL))
    save(window, "UI/TrainWindow.png")


# ---- the music: a slow waltz for a music box, in D minor, that stops one bar short ----

def music(rate=22050, beat=0.72):
    names = {n: i for i, n in enumerate("C C# D D# E F F# G G# A Bb B".split())}

    def freq(note):
        return 440.0 * 2 ** ((names[note[:-1]] - 9 + 12 * (int(note[-1]) - 4)) / 12)
    # A bar: bass, two chord notes, and the tune as (beat, note).
    bars = [("D3", "F4 A4", [(0, "A4"), (2, "D5")]), ("D3", "F4 A4", [(0, "F5"), (2, "E5")]),
            ("Bb2", "F4 D4", [(0, "D5"), (2, "Bb4")]), ("A2", "E4 G4", [(0, "C#5"), (2, "A4")]),
            ("G2", "D4 G4", [(0, "Bb4"), (2, "D5")]), ("D3", "F4 A4", [(0, "A4"), (2, "F4")]),
            ("E3", "G4 Bb4", [(0, "G4"), (1, "A4"), (2, "Bb4")]), ("A2", "E4 G4", [(0, "A4")]),
            ("D3", "F4 A4", [(0, "A4"), (2, "D5")]), ("D3", "F4 A4", [(0, "F5"), (2, "A5")]),
            ("G2", "D4 Bb4", [(0, "G5"), (1, "F5"), (2, "D5")]), ("C3", "E4 G4", [(0, "E5"), (2, "C5")]),
            ("Bb2", "D4 F4", [(0, "D5"), (2, "F5")]), ("G2", "D4 Bb4", [(0, "G5"), (1, "F5"), (2, "E5")]),
            ("A2", "E4 G4", [(0, "D5"), (1, "C#5"), (2, "E5")]), None]   # and there it isn't
    total = int(len(bars) * 3 * beat * rate)
    mix = [0.0] * total

    def pluck(at, note, loud, decay, partials):
        f, start = freq(note), int(at * rate)
        for i in range(int(min(decay * 5, 4.5) * rate)):
            t = i / rate
            level = loud * math.exp(-t / decay) * min(1.0, i / 60)
            mix[(start + i) % total] += level * sum(a * math.sin(2 * math.pi * f * k * t) for k, a in partials)
    for n, bar in enumerate(bars):
        if not bar:
            continue
        at = n * 3 * beat
        bass, chord, tune = bar
        pluck(at, bass, 0.20, 0.9, [(1, 1.0), (2, 0.3)])
        for b in (1, 2):
            for note in chord.split():
                pluck(at + b * beat, note, 0.045, 0.45, [(1, 1.0), (3, 0.15)])
        for b, note in tune:
            pluck(at + b * beat, note, 0.17, 0.75, [(1, 1.0), (4, 0.22), (6.3, 0.06)])
    top = max(map(abs, mix))
    path = os.path.join(OUT, "audio", "bgm")
    os.makedirs(path, exist_ok=True)
    with wave.open(os.path.join(path, "NightShift.wav"), "wb") as w:
        w.setparams((1, 2, rate, total, "NONE", ""))
        w.writeframes(b"".join(struct.pack("<h", int(v / top * 20000)) for v in mix))


if __name__ == "__main__":
    people()
    things()
    tiles()
    props()
    ui()
    music()
