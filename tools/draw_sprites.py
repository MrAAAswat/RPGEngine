"""Original sprites drawn as text, written into Resources/ at the game's sizes.

Each sprite is a list of rows; each character is one pixel, looked up in a
palette ('.' = transparent). The Chief is the exception: it is the officer
sprite (npcs/Security1_*) with a few changes. Run from the repo root (needs Pillow):

    python tools/draw_sprites.py

Replaces the Pokémon-specific images listed in docs/ART.md:
  npcs/Chief_*.png           (was Oak_*; from Security1_*; 16x24, 4 directions x 3 frames)
  npcs/CaseFile_Down.png     (was PokeBall_Down; 16x16)
  props/FilingCabinet.png    (was PokemonPC; 16x32)
  props/StudentCard.png      (was PokeBall: the card lying on a map; 16x16)
"""
import os
import sys

from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources")

PALETTE = {
    ".": (0, 0, 0, 0),
    "k": (40, 32, 40, 255),      # outline
    "S": (200, 150, 120, 255),   # skin, shadow
    "w": (238, 236, 226, 255),   # shirt, paper
    "t": (150, 40, 40, 255),     # tie, stamp
    "p": (58, 58, 72, 255),      # trousers
    "f": (215, 180, 110, 255),   # manila folder
    "F": (170, 135, 80, 255),    # folder, shadow
    "l": (140, 140, 140, 255),   # typed lines
    "g": (150, 155, 162, 255),   # metal
    "G": (108, 112, 120, 255),   # metal, shadow
    "L": (195, 200, 206, 255),   # metal, light
    "y": (205, 175, 90, 255),    # brass handle
}

# ---- the Chief: the officer sprite (Security1) with a darker uniform, grey
# hair and a moustache. The other sprites here are drawn from scratch. ----

CHIEF_RECOLOUR = {
    (106, 82, 189): (58, 66, 96),      # uniform -> dark navy
    (65, 57, 98): (34, 38, 56),        # uniform, shadow
    (164, 139, 238): (110, 122, 150),  # uniform, light
    (74, 49, 49): (170, 170, 175),     # hair at the back of the head -> grey
}
CHIEF_GREY = (170, 170, 175, 255)
CHIEF_MOUSTACHE = (120, 120, 125, 255)


def derive_chief(direction, suffix):
    """Security1_<direction><suffix>.png, recoloured, with grey sideburns and a
    moustache placed relative to the top of the cap (walking frames bob)."""
    img = Image.open(os.path.join(ROOT, "npcs", f"Security1_{direction}{suffix}.png")).convert("RGBA")
    assert img.size == (16, 24), img.size
    px = img.load()
    for y in range(img.height):
        for x in range(img.width):
            p = px[x, y]
            if p[3] and p[:3] in CHIEF_RECOLOUR:
                px[x, y] = CHIEF_RECOLOUR[p[:3]] + (255,)
    top = img.getbbox()[1]
    if direction == "Down":
        for x in range(6, 10):
            px[x, top + 10] = CHIEF_MOUSTACHE
        for x, y in [(2, 7), (12, 7), (3, 8), (12, 8)]:
            px[x, top + y] = CHIEF_GREY
    elif direction in ("Left", "Right"):
        for x in range(3, 6):
            px[x if direction == "Left" else 15 - x, top + 10] = CHIEF_MOUSTACHE
    return img


# ---- a case file: manila folder, typed sheet, red stamp ----

CASE_FILE = [
    "................",
    "................",
    "...kkkkk........",
    "..kfffffkkkkkk..",
    ".kwwwwwwwwwwwwk.",
    ".kfffffffffffFk.",
    ".kfwwwwwwwwffFk.",
    ".kfwlllllwwffFk.",
    ".kfwwwwwwwwffFk.",
    ".kffffffffffFFk.",
    ".kfttTfffffffFk.".replace("T", "t"),
    ".kftttffffffFFk.",
    ".kffffffffffFFk.",
    ".kFFFFFFFFFFFFk.",
    "..kkkkkkkkkkkk..",
    "................",
]

# ---- a student ID card lying on the ground: photo, name lines, red band ----

ID_CARD = [
    "................",
    "................",
    "................",
    "................",
    ".kkkkkkkkkkkkkk.",
    ".kttttttttttttk.",
    ".kwwwwwwwwwwwwk.",
    ".kwkkkwwlllllwk.",
    ".kwkSkwwwwwwwwk.",
    ".kwkpkwwllllwwk.",
    ".kwkkkwwwwwwwwk.",
    ".kwwwwwwlllwwwk.",
    ".kkkkkkkkkkkkkk.",
    "................",
    "................",
    "................",
]

# ---- a filing cabinet with papers on top (two tiles tall, like the old PC) ----

DRAWER = [
    ".kgkkkkkkkkkgGk.",
    ".kgkLLLLLLLkgGk.",
    ".kgkgggyyggkgGk.",
    ".kgkgggkkggkgGk.",
    ".kgkGGGGGGGkgGk.",
    ".kgkkkkkkkkkgGk.",
    ".kgggggggggggGk.",
]
FILING_CABINET = [
    "................",
    "................",
    "....kkkkkkk.....",
    "...kwwwwwwwk....",
    "..kwwlllwwwwk...",
    "..kkkkkkkkkkk...",
    ".kkkkkkkkkkkkkk.",
    ".kLLLLLLLLLLLLk.",
    ".kgggggggggggGk.",
] + DRAWER * 3 + [
    ".kGGGGGGGGGGGGk.",
    ".kkkkkkkkkkkkkk.",
]


def image(rows, size):
    w, h = size
    assert len(rows) == h, f"{len(rows)} rows, want {h}"
    img = Image.new("RGBA", size)
    for y, row in enumerate(rows):
        assert len(row) == w, f"row {y} is {len(row)} wide: {row!r}"
        for x, ch in enumerate(row):
            img.putpixel((x, y), PALETTE[ch])
    return img


def save(img, *path):
    full = os.path.join(ROOT, *path)
    img.save(full)
    print("wrote", os.path.relpath(full, os.path.join(ROOT, "..")))


def main():
    for direction in ("Down", "Up", "Left", "Right"):
        for suffix in ("", "2", "3"):
            save(derive_chief(direction, suffix), "npcs", f"Chief_{direction}{suffix}.png")
    save(image(CASE_FILE, (16, 16)), "npcs", "CaseFile_Down.png")
    save(image(FILING_CABINET, (16, 32)), "props", "FilingCabinet.png")
    save(image(ID_CARD, (16, 16)), "props", "StudentCard.png")


if __name__ == "__main__":
    sys.exit(main())
