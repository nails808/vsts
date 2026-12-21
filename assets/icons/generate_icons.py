#!/usr/bin/env python3
"""Generate standalone-app icons for DJDD-303 / 808 / 909 / SEQ.

Simplified, compact cartoon versions of each GUI, drawn with PIL:
  djdd-303  silver panel + knobs + step row
  djdd-808  black panel + coloured step buttons
  djdd-909  grey panel + buttons
  djdd-seq  monochrome step grid + red playhead column

Writes <slug>-1024.png (ICON_BIG) and <slug>-256.png (ICON_SMALL) next
to this script; JUCE turns them into .icns (macOS) / .ico (Windows).
Drawn at 2x and downscaled for smooth edges. Requires Pillow.
"""
import math
import os

from PIL import Image, ImageDraw, ImageFont

S = 2048  # supersampled canvas; final icon is 1024
HERE = os.path.dirname(os.path.abspath(__file__))
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def font(size):
    return ImageFont.truetype(FONT, size)


def panel(d, fill, outline, width=14):
    """Rounded-square device panel with a soft drop shadow."""
    d.rounded_rectangle([150, 190, S - 130, S - 110], radius=170,
                        fill=(0, 0, 0, 70))
    d.rounded_rectangle([130, 150, S - 130, S - 150], radius=170,
                        fill=fill, outline=outline, width=width)


def knob(d, cx, cy, r, body, cap, pointer):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=body,
              outline=(20, 20, 20), width=10)
    d.ellipse([cx - r * 0.62, cy - r * 0.62, cx + r * 0.62, cy + r * 0.62],
              fill=cap)
    a = math.radians(pointer)
    d.line([cx, cy, cx + r * 0.85 * math.sin(a), cy - r * 0.85 * math.cos(a)],
           fill=(240, 240, 240), width=22)


def knob_row(d, y, count, r, body, cap, angles):
    x0, x1 = 330, S - 330
    for i in range(count):
        cx = x0 + (x1 - x0) * i / (count - 1)
        knob(d, cx, y, r, body, cap, angles[i % len(angles)])


def step_buttons(d, y, h, colours, gap=18, radius=26, outline=(15, 15, 15)):
    n = len(colours)
    x0, x1 = 260, S - 260
    w = (x1 - x0 - gap * (n - 1)) / n
    for i, c in enumerate(colours):
        x = x0 + i * (w + gap)
        d.rounded_rectangle([x, y, x + w, y + h], radius=radius, fill=c,
                            outline=outline, width=8)


def save(img, slug):
    big = img.resize((1024, 1024), Image.LANCZOS)
    big.save(os.path.join(HERE, f"{slug}-1024.png"))
    big.resize((256, 256), Image.LANCZOS).save(
        os.path.join(HERE, f"{slug}-256.png"))
    print(f"wrote {slug}-1024.png / {slug}-256.png")


def icon_303():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    panel(d, (205, 208, 212), (70, 72, 76))            # silver panel
    d.rounded_rectangle([260, 260, 760, 470], radius=36,
                        fill=(35, 35, 38))              # display window
    d.text((510, 365), "303", font=font(170), fill=(255, 70, 50),
           anchor="mm")
    d.text((1350, 365), "DJDD-303", font=font(150), fill=(60, 62, 66),
           anchor="mm")
    knob_row(d, 760, 6, 118, (40, 40, 44), (120, 124, 130),
             [-120, -40, 30, 90, -80, 140])
    # piano-ish step row: white keys with black keys + red LEDs
    step_buttons(d, 1150, 330, [(245, 245, 245)] * 8, radius=30)
    for i in range(7):
        x = 260 + (S - 520) * (i + 1) / 8
        if i not in (2, 6):
            d.rounded_rectangle([x - 52, 1150, x + 52, 1360], radius=24,
                                fill=(25, 25, 28))
    for i in range(8):
        cx = 260 + (S - 520) * (i + 0.5) / 8
        d.ellipse([cx - 34, 1560, cx + 34, 1628],
                  fill=(230, 40, 30) if i % 4 == 0 else (90, 90, 95))
    save(img, "djdd-303")


def icon_808():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    panel(d, (28, 28, 32), (0, 0, 0))                   # black panel
    d.text((330, 380), "DJDD-808", font=font(160), fill=(245, 245, 245),
           anchor="lm")
    d.rounded_rectangle([S - 700, 290, S - 300, 470], radius=30,
                        fill=(60, 20, 16))
    d.text((S - 500, 380), "808", font=font(150), fill=(255, 90, 60),
           anchor="mm")
    knob_row(d, 800, 6, 112, (200, 200, 205), (70, 70, 76),
             [-100, 20, 110, -50, 70, -140])
    # classic 808 step colours, groups of four
    colours = ([(225, 45, 35)] * 4 + [(240, 130, 30)] * 4 +
               [(245, 205, 45)] * 4 + [(240, 240, 240)] * 4)
    step_buttons(d, 1180, 300, colours, gap=16, radius=24)
    for i in range(16):
        cx = 260 + (S - 520) * (i + 0.5) / 16
        d.ellipse([cx - 26, 1560, cx + 26, 1612],
                  fill=(255, 60, 45) if i % 4 == 0 else (110, 110, 115))
    save(img, "djdd-808")


def icon_909():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    panel(d, (150, 152, 156), (55, 56, 60))             # grey panel
    d.text((330, 380), "DJDD-909", font=font(160), fill=(30, 30, 34),
           anchor="lm")
    d.rounded_rectangle([S - 700, 290, S - 300, 470], radius=30,
                        fill=(30, 30, 34))
    d.text((S - 500, 380), "909", font=font(150), fill=(255, 150, 50),
           anchor="mm")
    knob_row(d, 800, 6, 112, (35, 35, 40), (210, 212, 216),
             [60, -90, 130, 0, -130, 40])
    colours = ([(240, 240, 240)] * 12 + [(225, 60, 45)] * 4)
    step_buttons(d, 1180, 300, colours, gap=16, radius=24)
    for i in range(16):
        cx = 260 + (S - 520) * (i + 0.5) / 16
        d.ellipse([cx - 26, 1560, cx + 26, 1612],
                  fill=(220, 40, 30) if i % 4 == 0 else (70, 70, 75))
    save(img, "djdd-909")


def icon_seq():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    panel(d, (24, 24, 27), (0, 0, 0))                   # monochrome panel
    d.text((330, 370), "DJDD-SEQ", font=font(185), fill=(240, 240, 240),
           anchor="lm")
    # 8 x 5 step grid, one red playhead column, some lit steps
    lit = {(0, 4), (1, 2), (2, 4), (3, 1), (4, 3), (5, 4), (6, 0), (7, 2)}
    cols, rows, red_col = 8, 5, 3
    x0, x1, y0, y1, gap = 300, S - 300, 620, 1620, 26
    w = (x1 - x0 - gap * (cols - 1)) / cols
    h = (y1 - y0 - gap * (rows - 1)) / rows
    for c in range(cols):
        for r in range(rows):
            x, y = x0 + c * (w + gap), y0 + r * (h + gap)
            if c == red_col:
                fill = (225, 40, 32) if (c, r) in lit else (120, 28, 24)
            elif (c, r) in lit:
                fill = (240, 240, 240)
            else:
                fill = (68, 68, 74)
            d.rounded_rectangle([x, y, x + w, y + h], radius=28, fill=fill)
    save(img, "djdd-seq")


if __name__ == "__main__":
    icon_303()
    icon_808()
    icon_909()
    icon_seq()
