"""Draws the panels behind menus into Resources/UI (original art).

    python tools/draw_panels.py

Choice*.png   the choice menu beside a dialogue: a top, a row (repeated) and a
              bottom, in the style of the dialogue box
PaperPage.png a sheet of paper on a dark desk, the whole screen: the notebook,
              the accusation and the endings
Needs Pillow. Gray only: the game's colour grade tones the picture.
"""
import os
import random

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources", "UI")
FRAME = [(150, 150, 150), (40, 40, 40), (40, 40, 40), (120, 120, 120)]   # from the outside in, 3 px each
PAPER = (214, 212, 206)


def choice(width=680, edge=12, row=40):
    whole = Image.new("RGB", (width, edge * 2 + row), PAPER)
    d = ImageDraw.Draw(whole)
    for i, colour in enumerate(FRAME):
        for px in range(3):
            o = i * 3 + px
            d.rectangle([o, o, width - 1 - o, whole.height - 1 - o], outline=colour)
    whole.crop((0, 0, width, edge)).save(os.path.join(OUT, "ChoiceTop.png"))
    whole.crop((0, edge, width, edge + row)).save(os.path.join(OUT, "ChoiceRow.png"))
    whole.crop((0, edge + row, width, edge * 2 + row)).save(os.path.join(OUT, "ChoiceBottom.png"))


def page(w=1280, h=720):
    rng = random.Random(7)
    img = Image.new("RGB", (w, h), (34, 32, 30))
    d = ImageDraw.Draw(img)
    for y in range(0, h, 90):                       # the desk: planks and their grain
        d.rectangle([0, y, w, y + 2], fill=(18, 17, 16))
        for _ in range(26):
            x, length, gy = rng.randrange(w), rng.randrange(40, 260), y + rng.randrange(6, 86)
            shade = rng.choice((29, 31, 38, 40))
            d.line([x, gy, x + length, gy], fill=(shade, shade - 1, shade - 2))
    x0, y0, x1, y1 = 40, 32, w - 40, h - 32
    d.rectangle([x0 + 10, y0 + 10, x1 + 10, y1 + 10], fill=(14, 13, 12))      # shadow
    d.rectangle([x0, y0, x1, y1], fill=PAPER, outline=(60, 60, 58), width=3)
    for y in range(y0 + 92, y1 - 20, 40):           # ruled
        d.line([x0 + 20, y, x1 - 20, y], fill=(196, 194, 188))
    d.line([x0 + 20, y0 + 70, x1 - 20, y0 + 70], fill=(90, 88, 84), width=3)  # under the title
    for _ in range(900):                            # flecks
        x, y = rng.randrange(x0 + 4, x1 - 4), rng.randrange(y0 + 4, y1 - 4)
        img.putpixel((x, y), (202, 200, 194))
    img.save(os.path.join(OUT, "PaperPage.png"))


if __name__ == "__main__":
    choice()
    page()
