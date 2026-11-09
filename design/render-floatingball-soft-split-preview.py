"""Render a static design illustration; this does not load or run SystemInformer.

Geometry and colors mirror floatingball.c at 84 logical pixels / 96 DPI.
Pillow font metrics approximate GDI; this is deliberately labelled non-runtime.
"""
from pathlib import Path
from math import cos, sin, radians
from html import escape
from PIL import Image, ImageDraw, ImageFont, ImageChops

ROOT = Path(__file__).resolve().parent
FONT_DIR = Path('C:/Windows/Fonts')
LATIN = FONT_DIR / 'segoeui.ttf'
SEMIBOLD = FONT_DIR / 'seguisb.ttf'
CJK = FONT_DIR / 'msyh.ttc'
CJK_BOLD = FONT_DIR / 'msyhbd.ttc'
WIDTH, HEIGHT = 720, 350
D = 168


def muldiv(a, b, c):
    return (a * b + c // 2) // c


def blend(a, b, amount):
    return tuple(x + int((y - x) * amount / 1000) for x, y in zip(a, b))


def color(c):
    return '#' + ''.join(f'{v:02x}' for v in c)


def font(size, bold=False, chinese=False):
    return ImageFont.truetype(str((CJK_BOLD if bold else CJK) if chinese else
                                  (SEMIBOLD if bold else LATIN)), max(size, 1))


def ink(text, face):
    bbox = face.getbbox(text, anchor='ls')
    return face.getlength(text), bbox[1], bbox[3] - bbox[1]


def fitted(text, height, width, max_height, bold=False, chinese=False, visible=False):
    face = font(height, bold, chinese)
    extent, top, ink_height = ink(text, face)
    measured_height = ink_height if visible else sum(face.getmetrics())
    fitted_height = height
    if extent > width:
        fitted_height = min(fitted_height, int(height * width / extent + .5))
    if measured_height > max_height:
        fitted_height = min(fitted_height, muldiv(height, max(max_height - 1, 1), measured_height))
    if fitted_height != height:
        face = font(max(fitted_height, 1), bold, chinese)
    return face


def make_widget(dark):
    surface = (43, 43, 43) if dark else (243, 243, 243)
    foreground = (255, 255, 255) if dark else (0, 0, 0)
    primary = (125, 190, 255) if dark else (35, 97, 174)
    secondary = (111, 214, 187) if dark else (24, 116, 96)
    upper = blend(surface, primary, 105 if dark else 65)
    lower = blend(surface, secondary, 85 if dark else 55)
    muted = blend(surface, foreground, 750 if dark else 720)
    border = blend(surface, foreground, 180 if dark else 120)
    track = blend(surface, foreground, 100 if dark else 80)
    divider = blend(surface, foreground, 225 if dark else 170)
    stroke = max(muldiv(D, 1, 160), 1)
    center = D // 2
    radius = center - max(muldiv(D, 3, 84), 1)
    ring_width = max(muldiv(D, 2, 84), 2)
    bitmap = Image.new('RGBA', (D, D))
    draw = ImageDraw.Draw(bitmap)
    draw.ellipse((0, 0, D-1, D-1), fill=border)
    draw.ellipse((stroke, stroke, D-stroke-1, D-stroke-1), fill=lower)
    clip = Image.new('L', (D, D))
    ImageDraw.Draw(clip).ellipse((stroke, stroke, D-stroke-1, D-stroke-1), fill=255)
    polygon = Image.new('L', (D, D))
    ImageDraw.Draw(polygon).polygon(((0, 0), (D, 0), (D, D//4), (0, D*3//4)), fill=255)
    bitmap.paste(Image.new('RGBA', (D, D), upper), (0, 0), ImageChops.multiply(clip, polygon))
    draw = ImageDraw.Draw(bitmap)
    ring_bounds = (center-radius, center-radius, center+radius, center+radius)
    # Pillow stroke is inward; expand half-width to approximate a centred GDI pen.
    rb = tuple(v + (-ring_width/2 if i < 2 else ring_width/2) for i, v in enumerate(ring_bounds))
    draw.ellipse(rb, outline=track, width=ring_width)
    draw.arc(rb, -90, -90 + 28*3.6, fill=primary, width=ring_width)
    for angle in (-90, -90+28*3.6):
        x = center + radius * cos(radians(angle))
        y = center + radius * sin(radians(angle))
        draw.ellipse((x-ring_width/2, y-ring_width/2, x+ring_width/2, y+ring_width/2), fill=primary)
    separator_radius = radius - muldiv(D, 8, 100)
    dx = muldiv(separator_radius, 8944, 10000)
    dy = dx // 2
    divider_width = max(muldiv(D, 1, 112), 1)
    draw.line((center-dx, center+dy, center+dx, center-dy), fill=divider, width=divider_width)
    clip_id = 'clip-dark' if dark else 'clip-light'
    svg = [f'<defs><clipPath id="{clip_id}"><circle cx="84" cy="84" r="{84-stroke}"/></clipPath></defs>',
           f'<circle cx="84" cy="84" r="84" fill="{color(border)}"/>',
           f'<circle cx="84" cy="84" r="{84-stroke}" fill="{color(lower)}"/>',
           f'<path d="M0 0H168V42L0 126Z" fill="{color(upper)}" clip-path="url(#{clip_id})"/>',
           f'<circle cx="84" cy="84" r="{radius}" fill="none" stroke="{color(track)}" stroke-width="{ring_width}"/>']
    end_x = center + radius * cos(radians(-90 + 28*3.6))
    end_y = center + radius * sin(radians(-90 + 28*3.6))
    svg.append(f'<path d="M84 {84-radius}A{radius} {radius} 0 0 1 {end_x:.3f} {end_y:.3f}" fill="none" stroke="{color(primary)}" stroke-width="{ring_width}" stroke-linecap="round"/>')
    svg.append(f'<path d="M{center-dx} {center+dy}L{center+dx} {center-dy}" stroke="{color(divider)}" stroke-width="{divider_width}"/>')

    def text_run(text, x, baseline, face, fill, bold=False, chinese=False):
        draw.text((x, baseline), text, font=face, fill=fill, anchor='ls')
        family = 'Microsoft YaHei' if chinese else 'Segoe UI'
        svg.append(f'<text x="{x:.3f}" y="{baseline:.3f}" font-family="{family}" font-size="{face.size}" font-weight="{600 if bold else 400}" fill="{color(fill)}">{escape(text)}</text>')

    for index, (label, value, tint) in enumerate((('CPU', '28', primary), ('内存', '64', secondary))):
        label_rect = [D*24//100, D*15//100, D*52//100, D*26//100]
        value_rect = [D*16//100, D*27//100, D*60//100, D*44//100]
        if index:
            label_rect = [D-label_rect[2], D-label_rect[3], D-label_rect[0], D-label_rect[1]]
            value_rect = [D-value_rect[2], D-value_rect[3], D-value_rect[0], D-value_rect[1]]
        l, t, r, b = label_rect
        label_font = fitted(label, D*14//100, r-l, b-t, True, index==1)
        text_width = label_font.getlength(label)
        ascent, descent = label_font.getmetrics()
        text_run(label, l + ((r-l)-text_width)/2, t + ((b-t)-ascent-descent)/2 + ascent,
                 label_font, tint, True, index==1)
        l, t, r, b = value_rect
        target_height = D*30//100
        unit_font = fitted('%', target_height//2, (r-l)//4, b-t, visible=True)
        unit_width, unit_top, unit_height = ink('%', unit_font)
        gap = max(target_height//20, 1)
        number_font = fitted('100', target_height, r-l-unit_width-gap, b-t, bold=True, visible=True)
        number_width, number_top, number_height = ink(value, number_font)
        baseline = t + ((b-t)-max(-number_top, -unit_top)-max(number_top+number_height, unit_top+unit_height))/2 + max(-number_top, -unit_top)
        number_x = l + ((r-l)-number_width-gap-unit_width)/2
        text_run(value, number_x, baseline, number_font, foreground, True)
        text_run('%', number_x+number_width+gap, baseline, unit_font, muted)
    return bitmap, '\n'.join(svg)


canvas = Image.new('RGB', (WIDTH, HEIGHT), '#ffffff')
draw = ImageDraw.Draw(canvas)
draw.rectangle((WIDTH//2, 0, WIDTH, HEIGHT), fill='#202020')
svg_parts = ['<svg xmlns="http://www.w3.org/2000/svg" width="720" height="350" viewBox="0 0 720 350">',
             '<title>Floating monitor: static design illustration, not a runtime screenshot</title>',
             '<rect width="360" height="350" fill="#ffffff"/>',
             '<rect x="360" width="360" height="350" fill="#202020"/>']


def page_label(text, x, y, fill, size=13, bold=False):
    f = font(size, bold)
    draw.text((x, y), text, font=f, fill=fill)
    baseline = y+f.getmetrics()[0]
    svg_parts.append(f'<text x="{x}" y="{baseline}" font-family="Segoe UI" font-size="{size}" font-weight="{600 if bold else 400}" fill="{fill}">{escape(text)}</text>')


for index, dark in enumerate((False, True)):
    origin = index * 360
    title_color = '#303843' if not dark else '#e5e9ef'
    detail_color = '#78808a' if not dark else '#9aa2ad'
    page_label('LIGHT' if not dark else 'DARK', origin+28, 22, title_color, 15, True)
    page_label('CPU 28%  /  Memory 64%', origin+28, 48, detail_color, 12)
    widget, widget_svg = make_widget(dark)
    canvas.paste(widget, (origin+28, 91), widget)
    small = widget.resize((84, 84), Image.Resampling.LANCZOS)
    canvas.paste(small, (origin+242, 132), small)
    page_label('2x detail', origin+82, 269, detail_color, 12)
    page_label('84 px', origin+268, 229, detail_color, 12)
    suffix = 'dark' if dark else 'light'
    svg_parts.append(f'<g id="widget-{suffix}" transform="translate({origin+28} 91)">{widget_svg}</g>')
    # Reuse the graphic, not the translated parent group.
    svg_parts.append(f'<g transform="translate({origin+242} 132) scale(.5)">{widget_svg.replace("clip-"+suffix, "clip-"+suffix+"-small")}</g>')

page_label('STATIC DESIGN STUDY', 28, 317, '#7b828c', 10, True)
page_label('NOT A RUNTIME SCREENSHOT', 388, 317, '#a3aab4', 10, True)
svg_parts.append('</svg>')
(ROOT/'floatingball-soft-split-preview.svg').write_text('\n'.join(svg_parts), encoding='utf-8')
canvas.save(ROOT/'floatingball-soft-split-preview.png')
print(ROOT/'floatingball-soft-split-preview.svg')
print(ROOT/'floatingball-soft-split-preview.png')
