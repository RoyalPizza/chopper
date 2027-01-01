"""Draws the app icon, the hat of Tony Tony Chopper from One Piece: assets/chopper.ico.

Usage: python tools/make_icon.py [preview.png]
Needs Pillow. With a file name, also writes a preview showing every size on light and dark.
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw

ICON = Path(__file__).resolve().parent.parent / "assets" / "chopper.ico"
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
SIMPLE_UP_TO = 24  # sizes that leave out the small details
CANVAS = 1024
UNITS = 64  # the drawing is laid out on a 64 x 64 grid

HAT = (236, 112, 138)
HAT_SHADE = (204, 80, 110)
UNDERSIDE = (122, 46, 68)
WHITE = (255, 250, 244)


def scaled(points):
    return [value * CANVAS / UNITS for value in points]


def draw_icon(is_simple):
    image = Image.new("RGBA", (CANVAS, CANVAS), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)

    # Crown: a box with soft corners, a little wider at its flat top
    corner = 4
    draw.polygon(scaled([11, 7, 53, 7, 49, 48, 15, 48]), fill=HAT)
    draw.rounded_rectangle(scaled([11, 3, 53, 12]), scaled([corner])[0], fill=HAT)
    if not is_simple:
        draw.polygon(scaled([11, 7, 15, 7, 19, 48, 15, 48]), fill=HAT_SHADE)
        draw.pieslice(scaled([11, 3, 19, 11]), 180, 270, fill=HAT_SHADE)

    # Brim, seen from a little below
    draw.ellipse(scaled([1, 36, 63, 61]), fill=HAT)
    draw.ellipse(scaled([4, 44 if is_simple else 43, 60, 61]), fill=UNDERSIDE)

    # Cross, with square ends
    arm = 9.5 if is_simple else 9
    width = round(scaled([8 if is_simple else 7])[0])
    draw.line(scaled([32 - arm, 22 - arm, 32 + arm, 22 + arm]), fill=WHITE, width=width)
    draw.line(scaled([32 + arm, 22 - arm, 32 - arm, 22 + arm]), fill=WHITE, width=width)
    return image


def save_preview(images, path):
    sheet = Image.new("RGB", (sum(SIZES) + 12 * (len(SIZES) + 1), 560), (243, 243, 243))
    ImageDraw.Draw(sheet).rectangle([0, 280, sheet.width, 560], fill=(30, 34, 53))
    x = 12
    for image in images:
        for top in (12, 292):
            sheet.paste(image, (x, top), image)
        x += image.width + 12
    sheet.save(path)


def main():
    simple = draw_icon(True)
    full = draw_icon(False)
    images = [
        (simple if size <= SIMPLE_UP_TO else full).resize((size, size), Image.LANCZOS)
        for size in SIZES
    ]
    ICON.parent.mkdir(exist_ok=True)
    images[-1].save(ICON, sizes=[(size, size) for size in SIZES], append_images=images[:-1])
    if len(sys.argv) > 1:
        save_preview(images, sys.argv[1])


if __name__ == "__main__":
    main()
