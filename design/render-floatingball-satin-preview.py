"""Offline static illustration of the current satin floating-ball design.

This script creates only its PNG, without building, testing or launching the app.
Metric geometry, percent sizing and palette backgrounds come from current source.
The four barycentric triangles reproduce PhpFbpDrawSurface's six shared vertices.
Pillow text metrics, synthetic semibold, clipping and antialiasing approximate GDI;
this image is a design illustration, never an application screenshot.
"""

from pathlib import Path
import math

from PIL import Image, ImageChops, ImageDraw
from floatingball_preview import (
    LABEL, RENDER_SCALE, VALUE, actual_rect, blend, draw_label, draw_metric,
    face, muldiv, palette,
)


OUTPUT = Path(__file__).with_name("floatingball-satin-preview.png")
WIDTH, HEIGHT = 1080, 840


def satin_surface(diameter, colors):
    """Interpolate exactly the four triangles used by PhpFbpDrawSurface."""
    vertices = ((0, 0), (diameter, 0), (diameter, diameter // 4),
                (0, diameter * 3 // 4), (0, diameter), (diameter, diameter))
    triangles = ((0, 1, 2), (0, 2, 3), (3, 2, 5), (3, 5, 4))
    image = Image.new("RGBA", (diameter, diameter))
    pixels = image.load()
    for indices in triangles:
        a, b, c = (vertices[i] for i in indices)
        color_a, color_b, color_c = (colors[i] for i in indices)
        denominator = ((b[1] - c[1]) * (a[0] - c[0]) +
                       (c[0] - b[0]) * (a[1] - c[1]))
        for y in range(max(min(a[1], b[1], c[1]), 0),
                       min(max(a[1], b[1], c[1]) + 1, diameter)):
            for x in range(max(min(a[0], b[0], c[0]), 0),
                           min(max(a[0], b[0], c[0]) + 1, diameter)):
                wa = ((b[1] - c[1]) * (x - c[0]) +
                      (c[0] - b[0]) * (y - c[1])) / denominator
                wb = ((c[1] - a[1]) * (x - c[0]) +
                      (a[0] - c[0]) * (y - c[1])) / denominator
                wc = 1 - wa - wb
                if min(wa, wb, wc) >= -1e-9:
                    pixels[x, y] = tuple(round(wa * ca + wb * cb + wc * cc)
                                         for ca, cb, cc in zip(color_a, color_b, color_c)) + (255,)
    return image


def centered_arc(draw, center, radius, start, end, color, width, caps=False):
    """Pillow outlines are inside their box; expand it for GDI-like centering."""
    outer = radius + (width - 1) / 2
    box = (center - outer, center - outer, center + outer, center + outer)
    draw.arc(box, start, end, fill=color, width=width)
    if caps:
        cap_radius = width / 2
        for angle in (start, end):
            x = center + math.cos(math.radians(angle)) * radius
            y = center + math.sin(math.radians(angle)) * radius
            draw.ellipse((x - cap_radius, y - cap_radius,
                          x + cap_radius, y + cap_radius), fill=color)


def draw_ball(size, dark, enlargement=1):
    # All positions are calculated at the code's actual 2x render resolution.
    # Enlarging this same bitmap preserves the 84px layout and integer rounding.
    d = size * RENDER_SCALE
    center = d // 2
    background = palette(dark)["BackgroundColor"]
    foreground = (230, 236, 244) if dark else (38, 52, 70)
    cpu_color = (145, 184, 220) if dark else (66, 106, 143)
    memory_color = (131, 194, 179) if dark else (44, 117, 105)
    surface = blend((25, 33, 46) if dark else (244, 247, 251), background, 100)
    upper = blend(surface, cpu_color, 55 if dark else 25)
    lower = blend(surface, memory_color, 55 if dark else 25)
    muted = blend(surface, foreground, 750 if dark else 720)
    border = blend(surface, foreground, 220 if dark else 190)
    track = blend(surface, foreground, 130 if dark else 110)
    divider = blend(surface, foreground, 170 if dark else 160)
    highlight = blend(border, (180, 199, 222) if dark else (255, 255, 255),
                      120 if dark else 580)
    image = Image.new("RGBA", (d, d))
    draw = ImageDraw.Draw(image)
    draw.ellipse((0, 0, d - 1, d - 1), fill=border)
    stroke = max(muldiv(d, 1, 160), 1)
    surface_mask = Image.new("L", (d, d))
    ImageDraw.Draw(surface_mask).ellipse((stroke, stroke, d - stroke - 1,
                                         d - stroke - 1), fill=255)
    colors = (blend(upper, (255, 255, 255), 80 if dark else 600),
              upper, surface, surface, lower,
              blend(lower, (8, 15, 26), 140 if dark else 35))
    gradient = satin_surface(d, colors)
    image.paste(gradient, (0, 0), surface_mask)
    draw = ImageDraw.Draw(image)
    edge_inset = max(stroke // 2, 1)
    # GDI counter-clockwise from top-right to bottom-left crosses the upper rim.
    draw.arc((edge_inset, edge_inset, d - edge_inset - 1, d - edge_inset - 1),
             135, 315, fill=highlight, width=RENDER_SCALE // 2)
    inset = max(muldiv(d, 3, 84), 1)
    radius = max(center - inset, 1)
    ring_width = max(muldiv(d, 3, 168), RENDER_SCALE)
    centered_arc(draw, center, radius, 0, 360, track, ring_width)
    centered_arc(draw, center, radius, -90, -90 + 28 * 3.6,
                 cpu_color, ring_width, caps=True)
    divider_radius = max(radius - muldiv(d, 8, 100), 1)
    offset_x = muldiv(divider_radius, 8944, 10000)
    offset_y = offset_x // 2
    draw.line((center - offset_x, center + offset_y,
               center + offset_x, center - offset_y),
              fill=divider, width=max(muldiv(d, 1, 168), RENDER_SCALE // 2))
    for index, (label, value, color) in enumerate(
        (("CPU", 28, cpu_color), ("内存", 64, memory_color))
    ):
        draw_label(image, label, actual_rect(LABEL, d, bool(index)), color, d)
        draw_metric(image, value, actual_rect(VALUE, d, bool(index)),
                    foreground, muted, d)
    mask = Image.new("L", (d, d))
    ImageDraw.Draw(mask).ellipse((0, 0, d - 1, d - 1), fill=255)
    image.putalpha(ImageChops.multiply(image.getchannel("A"), mask))
    return image.resize((size * enlargement, size * enlargement), Image.Resampling.LANCZOS)


def text(draw, xy, value, size, color, anchor=None):
    draw.text(xy, value, font=face(size), fill=color, anchor=anchor)


def main():
    canvas = Image.new("RGB", (WIDTH, HEIGHT), "#E9EDF3")
    draw = ImageDraw.Draw(canvas)
    text(draw, (32, 22), "悬浮球 · 瓷白与墨蓝", 30, "#1D2634")
    text(draw, (33, 69), "静态设计示意，非运行截图", 18, "#53647B")
    text(draw, (33, 102), "连续柔光渐变 · 轻薄外环 · 当前数字排版 · 固定样本 CPU 28% / 内存 64%", 14, "#69788C")
    for index, dark in enumerate((False, True)):
        x0 = 32 + index * 524
        panel_color = "#181D25" if dark else "#FFFFFF"
        primary = "#ECF1F8" if dark else "#1D2634"
        secondary = "#A3B0C3" if dark else "#5E6C80"
        draw.rounded_rectangle((x0, 144, x0 + 492, 744), radius=20, fill=panel_color)
        text(draw, (x0 + 26, 164), "深墨蓝" if dark else "浅瓷白", 23, primary)
        text(draw, (x0 + 26, 202), "84 px 布局 · 3 倍放大展示", 14, secondary)
        hero = draw_ball(84, dark, enlargement=3)
        canvas.paste(hero, (x0 + 120, 241), hero)
        text(draw, (x0 + 246, 519), "细圆环 / 上沿微光 / 0.5 px 分隔线", 14, secondary, "mm")
        draw.line((x0 + 26, 546, x0 + 466, 546), fill="#303A49" if dark else "#E8EDF4")
        text(draw, (x0 + 26, 562), "原尺寸对比（请以图片 100% 比例查看）", 14, secondary)
        for size, cx in zip((56, 72, 84), (x0 + 92, x0 + 246, x0 + 400)):
            ball = draw_ball(size, dark)
            canvas.paste(ball, (cx - size // 2, 650 - size // 2), ball)
            text(draw, (cx, 712), f"{size} px", 14, primary, "mm")
    text(draw, (33, 766), "按当前源码的 6 顶点 / 4 三角形渐变与镜像数字框绘制，使用仓库内普惠体。", 14, "#53647B")
    text(draw, (33, 794), "Pillow 近似字体、字重及抗锯齿；GDI 实际显示、系统缩放与交互效果未验证。", 14, "#69788C")
    canvas.save(OUTPUT)
    print(f"Static design illustration: {OUTPUT}")
    print(f"{WIDTH} x {HEIGHT}; CPU 28 / memory 64; label {LABEL}; value {VALUE}")


if __name__ == "__main__":
    main()
