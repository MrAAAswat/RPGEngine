"""Makes the starter's pictures and tune: Lost Property's, in warm colours and with plain names.

    python games/starter/tools/draw_art.py      (needs nothing but Python)

That game's own script (games/lost_property/tools/draw_art.py) draws them in seven
blues and grays, dark to light. Here each picture's seven become others: a picture has
a ramp of seven colours, and what lies between two of the blues lies between the same two of
the ramp. Where one gray means two things (hair and coat), a rule looks at the place too.
"""
import os
import shutil
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
FROM = os.path.join(HERE, "..", "..", "lost_property", "Resources")
OUT = os.path.join(HERE, "..", "Resources")

# Lost Property's seven, as letters: k INK, n NAVY, s SLATE, t STEEL, f FOG, p PALE, w PAPER.
LETTERS = "knstfpw"
BLUES = ["10131f", "1c2238", "2f3a56", "4f6083", "8296b4", "b9c7d9", "e4ebf2"]


def rgb(c):
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))


KNOWN = {rgb(c): letter for c, letter in zip(BLUES, LETTERS)}


# ---- PNG files: 8-bit RGBA, as Pillow writes them. A picture is a list of rows of (r, g, b, a). ----

def read(path):
    data = open(os.path.join(FROM, path), "rb").read()
    at, packed = 8, b""
    while at < len(data):
        size, = struct.unpack(">I", data[at:at + 4])
        kind, body = data[at + 4:at + 8], data[at + 8:at + 8 + size]
        at += 12 + size
        if kind == b"IHDR":
            width, height, *form = struct.unpack(">IIBBBBB", body)
            assert form == [8, 6, 0, 0, 0], path
        elif kind == b"IDAT":
            packed += body
    raw, stride = zlib.decompress(packed), width * 4
    rows, above = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        how, row = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            a, b, c = row[i - 4] if i > 3 else 0, above[i], above[i - 4] if i > 3 else 0
            if how == 4:   # Paeth: whichever of the three is nearest to a + b - c
                guess = min((abs(b - c), 0, a), (abs(a - c), 1, b), (abs(a + b - 2 * c), 2, c))[2]
            else:
                guess = (0, a, b, (a + b) // 2)[how]
            row[i] = (row[i] + guess) & 255
        rows.append([tuple(row[i:i + 4]) for i in range(0, stride, 4)])
        above = row
    return rows


def write(path, rows):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    raw = b"".join(b"\0" + bytes(v for pixel in row for v in pixel) for row in rows)
    path = os.path.join(OUT, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


# ---- colours ----

def light(c):
    return c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11


def through(ramp):
    """A colour of Lost Property's in the ramp's colours."""
    stops = [(light(rgb(c)), rgb(new)) for c, new in zip(BLUES, ramp.split())]
    seen = {}

    def colour(c):
        if c not in seen:
            at = min(max(light(c), stops[0][0]), stops[-1][0])
            for (a, dark), (b, bright) in zip(stops, stops[1:]):
                if at <= b:
                    part = (at - a) / (b - a)
                    seen[c] = tuple(round(x + (y - x) * part) for x, y in zip(dark, bright))
                    break
        return seen[c]
    return colour


def recolour(source, goal, ramp, special=None, change=lambda row: row):
    """special(letter, x, y): another colour for that pixel, "" for none, None for the ramp's. change: a row, first."""
    colour = through(ramp)
    rows = []
    for y, row in enumerate(map(change, read(source))):
        out = []
        for x, (r, g, b, a) in enumerate(row):
            own = special(KNOWN.get((r, g, b), "?"), x, y) if special and a else None
            if a == 0 or own == "":
                out.append((0, 0, 0, 0))
            else:
                out.append((rgb(own) if own else colour((r, g, b))) + (a,))
        rows.append(out)
    write(goal, rows)


INK = "2b1d23"
WOOD = INK + " 4d3027 74492f 9c683f c4935c dfba83 f3e3c0"
PLASTER = "5a3a2c 7d5238 95663f e3cf9f 85573a f3e6c6 fff8e6"   # wallpaper over wooden panels
BRICK = INK + " 8c4a3c 9c5644 c98a63 e0c39a f7e2a4 fff3c9"
STONE = INK + " 6f675f 8f867a b5ab9b c8bfae dcd5c6 f2ede2"
LEAF = INK + " 2f5a34 3d7340 4f8f4a 7fbf5f a8d67c d9f0b0"
CREAM = INK + " 6b4a3a 8a5f42 b98550 a39482 f0dfba fdf5e0"


def tiles():
    sky = {"k": "8ecbe8", "w": "e8f7ff"}

    def tile(source, name, ramp, special=None):
        recolour(f"tiles/{source}.png", f"tiles/{name}.png", ramp, special)
    tile("Boards", "WoodFloor", f"{INK} 9b683f b27a4b bb8552 d09c68 dfba83 f3e3c0")
    tile("Checker", "CheckedFloor", f"{INK} bccfc5 cfdcd0 f0ead6 f3eedd f6f2e6 fffaf0")
    tile("Slab", "Stone", STONE)
    tile("Night", "Grass", "79b356 5a9543 5a9543 5a9543 5a9543 5a9543 5a9543")
    tile("WallTop", "WallTop", PLASTER)
    tile("WallLow", "Wall", PLASTER)
    tile("WallWindow", "WallWindow", PLASTER, lambda c, x, y: sky.get(c) if y < 8 else None)
    tile("Doorway", "Doorway", f"{INK} 4d3027 74492f b98550 85573a dfba83 f3e3c0")
    tile("BrickTop", "BrickTop", BRICK)
    tile("BrickLow", "Brick", BRICK)
    tile("BrickWindow", "BrickWindow", BRICK)


def props():
    def prop(source, name, ramp, special=None):
        recolour(f"props/{source}.png", f"props/{name}.png", ramp, special)
    books = ["b5483f", "4f8f6a", "d9a441", "4a7ba6", "efe0bd", "8a5a86", "c9723f"]
    shelf = read("props/Shelf.png")

    def book(c, x, y):
        if c in "ks" or y % 10 == 0 or not 2 < x < 45:
            return "3a241f" if c == "k" and 1 < x < 46 and 1 < y < 30 else None
        start = x
        while shelf[y][start - 1] == shelf[y][x]:   # a book is one colour from its left edge on
            start -= 1
        return books[(start * 5 + y // 10) % len(books)]
    prop("Shelf", "Bookcase", WOOD, book)
    prop("DeskPhone", "DeskPhone", WOOD, lambda c, x, y: {"k": "8f2f2b", "n": "c4493d", "p": "f3e3c0"}.get(c) if y < 9 else None)
    prop("DeskBook", "DeskBook", WOOD, lambda c, x, y: {"w": "fdf5e0", "f": "b9a98c"}.get(c) if y < 12 and 2 <= x <= 12 else None)
    prop("OfficeLamp", "Lamp", f"{INK} 4d3027 74492f 9c683f c9a04a f2c25a ffe9a8")
    prop("Calendar", "Calendar", CREAM, lambda c, x, y: "c4493d" if c == "t" else None)
    prop("Mirror", "Mirror", f"74492f 74492f 74492f 9c683f a9d3dd d3edf0 ffffff")
    prop("Clock", "Clock", CREAM)
    prop("LetterBox", "LetterBox", f"{INK} b23c36 b23c36 d3594b f0b59a fdf5e0 fdf5e0")
    prop("Bench", "Bench", WOOD)
    prop("Fern", "Plant", LEAF, lambda c, x, y: {"s": "b5623c", "f": "d98a5f"}.get(c) if y >= 14 else None)
    prop("Poster", "Painting", f"74492f 74492f 74492f 5f9a58 a5d5e8 8cc06c ffd76a", lambda c, x, y: "" if y > 13 else None)
    prop("Seat", "Armchair", f"{INK} 2f4f63 3a6178 4a7f98 72a9bd e9dcc0 fdf5e0")
    prop("Suitcase", "Suitcase", f"{INK} 5c3524 74412a a65f38 d9a86c f2c25a fdf5e0")
    # A letter to find, lying on a map and in the bag.
    for folder in ("props", "items"):
        recolour("props/Apology.png", f"{folder}/Letter.png", f"{INK} 6b4a3a 8a5f42 b98550 d8c49a e6d5ab fdf5e0",
                 lambda c, x, y: "c4493d" if c == "?" else None)


# ---- people: 16x24. Skin, hair, coat and trousers share grays, so the rule is by place. ----

SKIN, SKIN_SHADE, WHITE = "f2c9a1", "d59c74", "fdf5e0"


def person(kind, facing, lift=0):
    look = {   # hair, its shade, coat, its shade, trousers, trim
        "Player": ("6b3f2a", "4d2c20", "c4493d", "97342f", "3f4f6e", "f2c25a"),
        "Guard": ("a8a29a", "85807a", "3f6286", "2f4a68", "39404f", "f2c25a"),
        "Boy": ("e0a24a", "b87b32", "4f8f6a", "3a6f51", "6b5140", WHITE),
        "Woman": ("7a3b2a", "5a2a20", "b5638a", "8f4a6d", "8f4a6d", WHITE),
        "OldMan": ("eee6d8", "cfc5b4", "8a6d4b", "6b533a", "4c4a52", "b5483f"),
    }[kind]
    hair, hair_shade, coat, coat_shade, trousers, trim = look
    cap = {"Player": ("3f6286", "f2c25a"), "Guard": ("2f4a68", "f2c25a")}.get(kind)   # and its band

    def colour(c, x, y):
        y -= lift
        if facing == "Right":   # drawn as the left one, mirrored
            x = 15 - x
        if c == "k":
            return INK
        hand = y == 18 and kind != "Boy" and (x in (5, 6) if facing in ("Left", "Right") else x in (3, 12))
        if hand and c in "pf":
            return SKIN if c == "p" else SKIN_SHADE
        neck = 16 if kind == "Boy" else 13
        side = facing in ("Left", "Right")
        if y >= neck or (kind == "Boy" and facing == "Up" and y >= 15):
            if kind == "Woman" and c == "n" and y <= 16 and (facing == "Up" or x in ((11, 12) if side else (3, 12))):
                return hair   # it falls over the coat
            if kind == "Boy" and y == 15:
                return SKIN if c == "p" else SKIN_SHADE
            if y >= 21 and c in "sn" and kind != "Woman":
                return trousers
            if kind == "OldMan" and c == "f":
                return trim   # his scarf
            if c in "pwf":
                return trim if c != "w" or kind == "Guard" else WHITE
            dark = "s" if kind in ("Player", "Boy", "OldMan") else "n"
            return coat_shade if c == dark else coat
        # The head.
        if cap and y <= 5:
            return cap[1] if y == 5 else cap[0]
        if kind == "Boy":
            last = {"Down": 10, "Up": 14}.get(facing, 12)
            if c == "t":
                return hair_shade
            if c == "f" and y <= last and not (facing == "Up" and y == 14 and x == 11):
                return hair
        elif kind == "OldMan":
            if c == "w":
                return hair
            if c == "p" and ((side and 7 <= y <= 9 and x == 11) or (facing == "Up" and 6 <= y <= 11 and x >= 9)):
                return hair_shade
        elif kind == "Guard" and facing == "Up" and c == "p" and 8 <= y <= 10:
            return "bdb7ae"   # pinned up
        elif c in "nst":
            return hair_shade if c == ("n" if kind == "Player" else "s") else hair
        return {"p": SKIN, "f": SKIN_SHADE, "w": WHITE}.get(c, hair)
    return colour


def people():
    for source, kind in (("Stationmaster", "Guard"), ("Boy", "Boy"), ("Cellist", "Woman"), ("OldMan", "OldMan")):
        for facing in ("Down", "Up", "Left", "Right"):
            recolour(f"npcs/{source}_{facing}.png", f"npcs/{kind}_{facing}.png", WOOD, person(kind, facing))
    for i in range(12):   # three frames each way; running, the first of them is a pixel lower
        facing = ("Down", "Up", "Left", "Right")[i // 3]
        recolour(f"player/character_{i:03}.png", f"player/character_{i:03}.png", WOOD, person("Player", facing))
        recolour(f"player/run{i + 1}.png", f"player/run{i + 1}.png", WOOD, person("Player", facing, 1 if i % 3 == 0 else 0))


def ui():
    panel = f"{INK} 4d3027 74492f 9c683f d9a86c eadfc8 fdf6e3"
    for name in ("BWTextBox3", "ChoiceTop", "ChoiceRow", "ChoiceBottom", "MenuBoxUI"):
        recolour(f"UI/{name}.png", f"UI/{name}.png", panel)
    # The start menu's box begins 40 pixels further left, so that the cursor is well inside it.
    recolour("UI/MenuBoxUI2.png", "UI/MenuBoxUI2.png", panel, change=lambda row: row[40:120] + row[120:121] * 40 + row[120:])

    def bag(c, x, y):   # on the left what is shown (its name is in white) and its picture, on the right the list
        if not (9 <= x < 375 and 9 <= y < 711):
            return None
        if x >= 371:   # the heading ends before it, the cursor of a shop begins after it (376)
            return INK if x >= 373 else "9c683f"
        away = max(abs(x - 252), abs(y - 616))
        return "fdf6e3" if away < 70 else INK if away < 73 else "74492f"
    recolour("UI/itemstorage_bg.png", "UI/itemstorage_bg.png", panel, bag)
    recolour("UI/Cursor.png", "UI/Cursor.png", f"{INK} b23c36 c4493d d3594b f0b59a fdf5e0 fdf5e0")
    recolour("UI/PaperPage.png", "UI/PaperPage.png", "4a6b5c 527566 74492f 9c683f d9a86c eadfc8 fdf6e3")


if __name__ == "__main__":
    tiles()
    props()
    people()
    ui()
    os.makedirs(os.path.join(OUT, "audio", "bgm"), exist_ok=True)
    shutil.copyfile(os.path.join(FROM, "audio", "bgm", "NightShift.wav"), os.path.join(OUT, "audio", "bgm", "Tune.wav"))
