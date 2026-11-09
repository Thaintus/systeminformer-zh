"""Render a static layout illustration, never a SystemInformer screenshot.

Reads the current C geometry, percent ratio and default palettes. Pillow uses
the bundled PuHui font file; its rasterization and synthetic weight are only an
approximation of GDI. Running this script renders this design image only.
"""

from pathlib import Path
import math
import re

from PIL import Image, ImageChops, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "SystemInformer/floatingball.c").read_text(encoding="utf-8")
THEME = (ROOT / "phlib/theme.c").read_text(encoding="utf-8")
FONT_PATH = ROOT / "SystemInformer/resources/Fonts/AlibabaPuHuiTi-3-55-Regular.ttf"
OUTPUT = Path(__file__).with_name("floatingball-metric-preview.png")
WIDTH, HEIGHT = 1080, 790
RENDER_SCALE = int(re.search(r"#define FBP_RENDER_SCALE (\d+)", SOURCE)[1])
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


def draw_ball(size, dark, cpu, memory):
    d = size * RENDER_SCALE
    center = d // 2
    p = palette(dark)
    background, foreground = p["BackgroundColor"], p["TextColor"]
    cpu_color = (117, 186, 255) if dark else (0, 103, 192)
    memory_color = (107, 214, 191) if dark else (19, 125, 112)
    surface = blend(p["Background2Color"], background, 200)
    upper = blend(surface, cpu_color, 80 if dark else 40)
    lower = blend(surface, memory_color, 80 if dark else 40)
    muted = blend(surface, foreground, 750 if dark else 720)
    border = blend(surface, foreground, 180 if dark else 120)
    track = blend(surface, foreground, 80 if dark else 60)
    divider = blend(surface, foreground, 190 if dark else 140)
    load_color = ((255, 128, 136) if dark else (203, 48, 65)) if cpu >= 90 else (
        ((255, 199, 103) if dark else (172, 104, 0)) if cpu >= 70 else cpu_color
    )
    image = Image.new("RGBA", (d, d))
    draw = ImageDraw.Draw(image)
    draw.ellipse((0, 0, d - 1, d - 1), fill=border)
    edge = max(muldiv(d, 1, 160), 1)
    ellipse = (edge, edge, d - edge - 1, d - edge - 1)
    draw.ellipse(ellipse, fill=lower)
    circle_mask = Image.new("L", (d, d))
    ImageDraw.Draw(circle_mask).ellipse(ellipse, fill=255)
    upper_mask = Image.new("L", (d, d))
    ImageDraw.Draw(upper_mask).polygon(
        [(0, 0), (d, 0), (d, d / 4), (0, d * 3 / 4)], fill=255
    )
    image.paste(upper, (0, 0, d, d), ImageChops.multiply(circle_mask, upper_mask))
    draw = ImageDraw.Draw(image)
    inset = max(muldiv(d, 3, 84), 1)
    radius = max(center - inset, 1)
    ring_width = max(muldiv(d, 2, 84), RENDER_SCALE)
    ring_box = (center - radius, center - radius, center + radius, center + radius)
    draw.ellipse(ring_box, outline=track, width=ring_width)
    if cpu:
        draw.arc(ring_box, -90, -90 + cpu * 3.6, fill=load_color, width=ring_width)
        if cpu < 100:
            cap_radius = ring_width / 2
            cap_track = radius - cap_radius + 0.5
            for angle in (-90, -90 + cpu * 3.6):
                x = center + math.cos(math.radians(angle)) * cap_track
                y = center + math.sin(math.radians(angle)) * cap_track
                draw.ellipse((x - cap_radius, y - cap_radius, x + cap_radius, y + cap_radius),
                             fill=load_color)
    divider_radius = max(radius - muldiv(d, 8, 100), 1)
    offset_x = muldiv(divider_radius, 8944, 10000)
    offset_y = offset_x // 2
    draw.line((center - offset_x, center + offset_y, center + offset_x, center - offset_y),
              fill=divider, width=max(muldiv(d, 1, 112), 1))
    for index, (name, value, label_color) in enumerate(
        (("CPU", cpu, cpu_color), ("内存", memory, memory_color))
    ):
        draw_label(image, name, actual_rect(LABEL, d, bool(index)), label_color, d)
        draw_metric(image, value, actual_rect(VALUE, d, bool(index)), foreground, muted, d)
    outer = Image.new("L", (d, d))
    ImageDraw.Draw(outer).ellipse((0, 0, d - 1, d - 1), fill=255)
    image.putalpha(ImageChops.multiply(image.getchannel("A"), outer))
    return image.resize((size, size), Image.Resampling.LANCZOS)


def text(draw, xy, value, size, color, anchor=None):
    draw.text(xy, value, font=face(size), fill=color, anchor=anchor)


def main():
    canvas = Image.new("RGB", (WIDTH, HEIGHT), "#E9EDF3")
    draw = ImageDraw.Draw(canvas)
    text(draw, (32, 23), "悬浮球 · 数字与百分号排版", 28, "#1D2634")
    text(draw, (33, 68), "静态排版示意，非运行截图", 18, "#53647B")
    text(draw, (33, 99), "读取当前源码比例 · 使用仓库内阿里巴巴普惠体 3.0 字体文件", 14, "#69788C")
    for index, dark in enumerate((False, True)):
        x0 = 32 + index * 524
        panel = (x0, 142, x0 + 492, 708)
        panel_color = "#181D25" if dark else "#FFFFFF"
        primary = "#ECF1F8" if dark else "#1D2634"
        secondary = "#A3B0C3" if dark else "#5E6C80"
        draw.rounded_rectangle(panel, radius=18, fill=panel_color)
        text(draw, (x0 + 24, 164), "深色" if dark else "浅色", 22, primary)
        text(draw, (x0 + 24, 201), "126 px · CPU 49% / 内存 86%", 14, secondary)
        hero = draw_ball(126, dark, 49, 86)
        canvas.paste(hero, (x0 + 183, 239), hero)
        text(draw, (x0 + 246, 382), "数字占主位，百分号位于右上肩部", 14, secondary, "mm")
        draw.line((x0 + 24, 414, x0 + 468, 414), fill="#303A49" if dark else "#E8EDF4")
        text(draw, (x0 + 24, 433), "实际像素尺寸小样（原图 100% 查看）", 14, secondary)
        centers = (x0 + 74, x0 + 192, x0 + 364)
        for size, values, cx in zip((64, 84, 160), ((100, 8), (49, 86), (100, 8)), centers):
            ball = draw_ball(size, dark, *values)
            canvas.paste(ball, (cx - size // 2, 554 - size // 2), ball)
            text(draw, (cx, 657), f"{size} px", 14, primary, "mm")
            text(draw, (cx, 682), f"{values[0]} / {values[1]}", 12, secondary, "mm")
    text(draw, (33, 731), "Pillow 对字重、抗锯齿和颜色作近似呈现；GDI 最终效果未验证。", 14, "#53647B")
    text(draw, (33, 758), f"数字框 {VALUE}%，上下镜像 · % 目标字高 {PERCENT_RATIO}% · 未加载或运行主程序", 12, "#69788C")
    canvas.save(OUTPUT)
    print(f"Static design preview: {OUTPUT}")
    print(f"Size: {WIDTH} x {HEIGHT}; font: {FONT_PATH.name}; GDI not verified")


if __name__ == "__main__":
    main()
