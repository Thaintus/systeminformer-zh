"""Shared source geometry and text drawing for offline design illustrations."""

from pathlib import Path
import math
import re

from PIL import Image, ImageChops, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "SystemInformer/floatingball.c").read_text(encoding="utf-8")
RENDER_HEADER = (ROOT / "SystemInformer/include/floatingballrender.h").read_text(encoding="utf-8")
THEME = (ROOT / "phlib/theme.c").read_text(encoding="utf-8")
FONT_PATH = ROOT / "SystemInformer/resources/Fonts/AlibabaPuHuiTi-3-55-Regular.ttf"
RENDER_SCALE = int(re.search(r"#define PH_FBP_RENDER_SCALE (\d+)", RENDER_HEADER)[1])
PERCENT_RATIO = int(re.search(r"#define FBP_PERCENT_HEIGHT_RATIO (\d+)", SOURCE)[1])
UNIT_WIDTH_RATIO = int(re.search(r"LONG unitWidth = max\(MulDiv\(maxHeight, (\d+), 100\)", SOURCE)[1])


def source_rect(name):
    match = re.search(
        rf"SetRect\(&{name}, diameter \* (\d+) / 100, diameter \* (\d+) / 100,"
        rf"\s*diameter \* (\d+) / 100, diameter \* (\d+) / 100\);",
        SOURCE,
    )
    return tuple(map(int, match.groups()))


LABEL = source_rect("labelRect")
VALUE = source_rect("valueRect")


def palette(dark):
    name = "Dark" if dark else "Light"
    body = re.search(
        rf"PhpWindowTheme{name}Palette\s*=\s*\{{(.*?)\}};", THEME, re.S
    )[1]
    return {
        field: tuple(map(int, (r, g, b)))
        for r, g, b, field in re.findall(
            r"RGB\((\d+),\s*(\d+),\s*(\d+)\),?\s*//\s*(\w+)", body
        )
    }


def muldiv(a, b, c):
    return (a * b + c // 2) // c


def blend(start, end, amount):
    return tuple(a + int((b - a) * amount / 1000) for a, b in zip(start, end))


def face(size):
    return ImageFont.truetype(str(FONT_PATH), max(int(size), 1))


def measure(text, font, bold=False):
    # GDI synthesizes FW_SEMIBOLD from the bundled Regular file. A small stroke
    # approximates that weight here and is included in the measured ink bounds.
    stroke = max(1, round(font.size * 0.012)) if bold else 0
    bbox = font.getbbox(text, anchor="ls", stroke_width=stroke)
    return math.ceil(font.getlength(text)), bbox[1], bbox[3] - bbox[1], stroke


def fitted_font(text, width, max_height, requested, bold=False):
    requested = max(requested, 1)
    width, max_height = max(width, 1), max(max_height, 1)
    font = face(requested)
    w, top, height, stroke = measure(text, font, bold)
    if w > width or height > max_height:
        fitted = requested
        if w > width:
            fitted = min(fitted, muldiv(requested, width, w))
        if height > max_height:
            fitted = min(fitted, muldiv(requested, max(max_height - 1, 1), height))
        fitted = max(fitted, 1)
        while True:
            font = face(fitted)
            w, top, height, stroke = measure(text, font, bold)
            if (w <= width and height <= max_height) or fitted == 1:
                break
            fitted -= 1
    return font, (w, top, height, stroke)


def actual_rect(rect, diameter, mirrored=False):
    rect = tuple(diameter * value // 100 for value in rect)
    if mirrored:
        return (diameter - rect[2], diameter - rect[3],
                diameter - rect[0], diameter - rect[1])
    return rect


def clipped_text(image, text, rect, origin, font, color, stroke=0):
    layer = Image.new("RGBA", image.size)
    draw = ImageDraw.Draw(layer)
    draw.text(origin, text, font=font, fill=color, anchor="ls",
              stroke_width=stroke, stroke_fill=color)
    mask = Image.new("L", image.size)
    ImageDraw.Draw(mask).rectangle((rect[0], rect[1], rect[2] - 1, rect[3] - 1), fill=255)
    layer.putalpha(ImageChops.multiply(layer.getchannel("A"), mask))
    image.alpha_composite(layer)


def draw_label(image, text, rect, color, diameter):
    left, top, right, bottom = rect
    font, (w, ink_top, h, stroke) = fitted_font(
        text, right - left, bottom - top, diameter * 12 // 100
    )
    # Labels use DrawText's line box in GDI. Center the real glyphs for this
    # illustration, so CJK font ascent differences are not hidden by another font.
    clipped_text(image, text, rect,
                 (left + (right - left - w) // 2,
                  top + (bottom - top - h) // 2 - ink_top), font, color, stroke)


def draw_metric(image, value, rect, foreground, secondary, diameter):
    left, top, right, bottom = rect
    width, max_height = right - left, bottom - top
    gap = max(max_height // 20, 1)
    unit_width = max(muldiv(max_height, UNIT_WIDTH_RATIO, 100), 1)
    reference = "100" if value >= 100 else "88"
    number_font, (_, _, ref_height, _) = fitted_font(
        reference, width, max_height, max(diameter * 40 // 100, max_height * 2), True
    )
    unit_height = max(muldiv(ref_height, PERCENT_RATIO, 100), 1)
    unit_font, (unit_w, unit_top, unit_h, unit_stroke) = fitted_font(
        "%", unit_width, unit_height, unit_height * 2
    )
    text = str(value)
    number_w, number_top, number_h, number_stroke = measure(text, number_font, True)
    x = left + (width - number_w) // 2
    number_y = top + (max_height - number_h) // 2
    unit_y = number_y
    unit_rect = (x + number_w + gap, top, x + number_w + gap + unit_width, bottom)
    clipped_text(image, text, rect, (x, number_y - number_top),
                 number_font, foreground, number_stroke)
    clipped_text(image, "%", unit_rect, (unit_rect[0], unit_y - unit_top),
                 unit_font, secondary, unit_stroke)
