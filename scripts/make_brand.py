#!/usr/bin/env python3
"""Draws every GstPipeStudio brand file from one geometry: the mark SVG, the hicolor icon PNGs and the intro GIF.

The mark: three arcs (three linked elements) draw the G, the crossbar is a link plugging into a live pad, and the tile
around them is the package that ships. The intro plays that story once: Design, Observe, Ship, then the wordmark.

Usage: python3 scripts/make_brand.py        (needs Pillow; writes into apps/studio)
"""
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
LOGO = ROOT / "apps/studio/assets/logo"
ICONS = ROOT / "apps/studio/packaging/icons/hicolor"

# Dark theme tokens (the design system's tokens.json).
CANVAS, SURFACE, LINE, LINE_STRONG = "#111413", "#171b1a", "#2a302e", "#66706b"
INK, INK_MUTED, INK_FAINT = "#e6ebe8", "#97a19c", "#5d6762"
ACCENT, LIVE, GRID = "#6edc9f", "#7ab8ff", "#232927"

# ---- the mark, in a 128 unit box -------------------------------------------------------------------------------------
R, STROKE, PAD = 34, 11, 9
SEGMENTS = [-40.0, -141.67, -243.33]  # each element arc starts here and runs 71.67 degrees counter-clockwise
SEGMENT_SWEEP = 71.67
LINK_ARC = 15.0                        # the crossbar's short arc, from 15 degrees back to 0, then a line to x = 72


def point(angle):
    a = math.radians(angle)
    return 64 + R * math.cos(a), 64 + R * math.sin(a)


def svg_path(a0, a1):
    (x0, y0), (x1, y1) = point(a0), point(a1)
    return f"M{x0:.2f} {y0:.2f}A{R} {R} 0 0 0 {x1:.2f} {y1:.2f}"


def mark_svg(tile, border, ink, accent):
    arcs = "".join(
        f'  <path d="{svg_path(s, s - SEGMENT_SWEEP)}" fill="none" stroke="{ink}" stroke-width="{STROKE}" stroke-linecap="round"/>\n'
        for s in SEGMENTS)
    link = f"{svg_path(LINK_ARC, 0)}H72"
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="512" height="512">\n'
            f'  <rect x="2" y="2" width="124" height="124" rx="28" fill="{tile}" stroke="{border}" stroke-width="3"/>\n'
            f"{arcs}"
            f'  <path d="{link}" fill="none" stroke="{accent}" stroke-width="{STROKE}" stroke-linecap="round" stroke-linejoin="round"/>\n'
            f'  <circle cx="64" cy="64" r="{PAD}" fill="{accent}"/>\n'
            "</svg>\n")


def draw_mark(d, ox, oy, size, *, tile=1.0, tile_scale=1.0, segs=(1, 1, 1), link=1.0, pad=1.0, tile_fill=SURFACE):
    """The mark at (ox, oy), size px wide. Every part has its own progress (0..1) so the intro can build it."""
    u = size / 128
    cx, cy = ox + 64 * u, oy + 64 * u
    if tile > 0:
        half = 62 * u * tile_scale
        d.rounded_rectangle([cx - half, cy - half, cx + half, cy + half], radius=28 * u * tile_scale,
                            fill=blend(CANVAS, tile_fill, tile), outline=blend(CANVAS, LINE, tile),
                            width=max(1, round(3 * u * tile_scale)))
    w = STROKE * u
    r = R * u
    box = [cx - r - w / 2, cy - r - w / 2, cx + r + w / 2, cy + r + w / 2]

    def cap(angle, colour):
        x, y = cx + r * math.cos(math.radians(angle)), cy + r * math.sin(math.radians(angle))
        d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=colour)

    for start, p in zip(SEGMENTS, segs):
        if p <= 0:
            continue
        end = start - SEGMENT_SWEEP * p
        d.arc(box, end, start, fill=INK, width=round(w))
        cap(start, INK)
        cap(end, INK)
    if link > 0:
        arc_p = min(1.0, link / 0.3)  # the arc is the first 30% of the drawing, the line the rest
        d.arc(box, LINK_ARC - LINK_ARC * arc_p, LINK_ARC, fill=ACCENT, width=round(w))
        cap(LINK_ARC, ACCENT)
        cap(LINK_ARC - LINK_ARC * arc_p, ACCENT)
        if link > 0.3:
            x1 = cx + r - (r - 8 * u) * (link - 0.3) / 0.7
            d.rectangle([x1, cy - w / 2, cx + r, cy + w / 2], fill=ACCENT)
            d.ellipse([x1 - w / 2, cy - w / 2, x1 + w / 2, cy + w / 2], fill=ACCENT)
    if pad > 0:
        p = PAD * u * pad
        d.ellipse([cx - p, cy - p, cx + p, cy + p], fill=ACCENT)


def render_icon(size):
    s = 8  # supersample, then downscale for clean edges
    img = Image.new("RGBA", (size * s, size * s), (0, 0, 0, 0))
    draw_mark(ImageDraw.Draw(img), 0, 0, size * s)
    return img.resize((size, size), Image.LANCZOS)


# ---- the intro ---------------------------------------------------------------------------------------------------------
def rgb(h):
    if isinstance(h, tuple):
        return h[:3]
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def blend(a, b, t):
    t = max(0.0, min(1.0, t))
    ca, cb = rgb(a), rgb(b)
    return tuple(round(x + (y - x) * t) for x, y in zip(ca, cb))


def clamp(t):
    return max(0.0, min(1.0, t))


def span(now, start, dur):
    return clamp((now - start) / dur)


def ease_out(t):
    return 1 - (1 - t) ** 3


def ease_back(t):  # a small overshoot, like the CSS cubic-bezier(.3,1.6,.5,1)
    c = 1.7
    return 1 + (c + 1) * (t - 1) ** 3 + c * (t - 1) ** 2


def font(size, bold=False, mono=False):
    names = (["DejaVuSansMono-Bold.ttf", "DejaVuSansMono.ttf"] if mono else ["DejaVuSans-Bold.ttf"] if bold else ["DejaVuSans.ttf"])
    for n in names:
        for base in ("/usr/share/fonts/truetype/dejavu/", ""):
            try:
                return ImageFont.truetype(base + n, size)
            except OSError:
                pass
    return ImageFont.load_default()


W, H = 960, 540
NODES = [(195, "camera", "nvurisrcbin"), (405, "detect", "nvinfer"), (615, "display", "nveglglessink")]


def frame(now, scale):
    k = scale
    img = Image.new("RGB", (round(W * k), round(H * k)), rgb(CANVAS))
    d = ImageDraw.Draw(img)
    f_b, f_m, f_name, f_tag, f_step = font(round(13 * k), bold=True), font(round(11 * k), mono=True), font(round(44 * k), bold=True), font(round(14 * k)), font(round(11 * k), bold=True)

    for gx in range(8, W, 16):  # the canvas dot grid, fading from the centre
        for gy in range(8, H, 16):
            fade = 1 - min(1.0, math.hypot((gx - 480) / 480, (gy - 270) / 270))
            if fade > 0.05:
                c = blend(CANVAS, GRID, min(1.0, fade * 1.6))
                d.ellipse([(gx - 1.2) * k, (gy - 1.2) * k, (gx + 1.2) * k, (gy + 1.2) * k], fill=c)

    # Acts 1 and 2: three elements land, link, run; then the row folds into the centre.
    fold = ease_out(span(now, 2050, 500))
    row_alpha = 1 - fold
    sc = 1 - 0.75 * fold

    def fx(x):
        return (480 + (x - 480) * sc) * k

    def fy(y):
        return (270 + (y - 270) * sc) * k

    if row_alpha > 0.01:
        layer = Image.new("RGB", img.size, rgb(CANVAS))
        layer.paste(img)
        ld = ImageDraw.Draw(layer)
        for i, (x, name, factory) in enumerate(NODES):
            a = ease_out(span(now, 100 + 200 * i, 350))
            if a <= 0:
                continue
            y = 240 - 10 * (1 - a)
            glow = span(now, 1150 + 250 * i, 500)
            glow_a = (glow / 0.4) if glow < 0.4 else 1 - 0.5 * (glow - 0.4) / 0.6
            border = blend(LINE, LIVE, glow_a if glow > 0 else 0)
            ld.rounded_rectangle([fx(x), fy(y), fx(x + 150), fy(y + 64)], radius=10 * k * sc,
                                 fill=blend(CANVAS, SURFACE, a), outline=blend(CANVAS, border, a), width=max(1, round(k)))
            if sc > 0.6:
                ld.text((fx(x + 12), fy(y + 10)), name, font=f_b, fill=blend(CANVAS, INK, a))
                ld.text((fx(x + 12), fy(y + 32)), factory, font=f_m, fill=blend(CANVAS, INK_MUTED, a))
        for i, (start, x0) in enumerate(((650, 345), (800, 555))):
            p = ease_out(span(now, start, 250))
            if p > 0:
                ld.line([fx(x0), fy(282), fx(x0 + 60 * p), fy(282)], fill=ACCENT, width=max(1, round(2 * k)))
        pads = [(345, 800), (405, 800), (555, 950), (615, 950)]
        for x, on_at in pads:
            if now >= 100:
                on = now >= on_at
                r = 5 * k * sc
                ld.ellipse([fx(x) - r, fy(282) - r, fx(x) + r, fy(282) + r], fill=ACCENT if on else SURFACE,
                           outline=ACCENT if on else LINE_STRONG, width=max(1, round(2 * k)))
        p = span(now, 1100, 800)
        if 0 < p < 1:
            px = 195 + 570 * (p * p * (3 - 2 * p))
            r = 6 * k
            ld.ellipse([fx(px) - r - 4 * k, fy(282) - r - 4 * k, fx(px) + r + 4 * k, fy(282) + r + 4 * k], fill=CANVAS)
            ld.ellipse([fx(px) - r, fy(282) - r, fx(px) + r, fy(282) + r], fill=LIVE)
        chip = ease_out(span(now, 1700, 250))
        if chip > 0 and sc > 0.6:
            x0, y0 = fx(700), fy(226)
            ld.rounded_rectangle([x0, y0, x0 + 72 * k, y0 + 22 * k], radius=11 * k, fill=blend(CANVAS, "#1e2322", chip),
                                 outline=blend(CANVAS, LINE, chip))
            ld.ellipse([x0 + 9 * k, y0 + 7.5 * k, x0 + 16 * k, y0 + 14.5 * k], fill=blend(CANVAS, LIVE, chip))
            ld.text((x0 + 22 * k, y0 + 4 * k), "30 fps", font=f_m, fill=blend(CANVAS, LIVE, chip))
        img = Image.blend(img, layer, row_alpha)
        d = ImageDraw.Draw(img)

    # Narration: Design, Observe, Ship light in turn, then fade.
    steps_alpha = 1 - span(now, 3100, 300)
    if steps_alpha > 0:
        words = ["DESIGN", "OBSERVE", "SHIP"]
        widths = [d.textlength(w, font=f_step) for w in words]
        gap = 32 * k
        x = (W * k - sum(widths) - gap * 2) / 2
        for i, (word, wid) in enumerate(zip(words, widths)):
            t = span(now, 1050 * i if i < 2 else 2050, 1000)
            colour = ACCENT if 0.15 <= t <= 0.8 else (INK_MUTED if t > 0.8 else INK_FAINT)
            d.text((x, 360 * k), word, font=f_step, fill=blend(CANVAS, colour, steps_alpha))
            x += wid + gap

    # Act 3: the tile closes around the pipeline, the G draws, the link goes live; then the wordmark.
    name_w = d.textlength("GstPipeStudio", font=f_name) / k
    lock_w = 112 + 24 + max(name_w, d.textlength("Design, observe and ship GStreamer pipelines.", font=f_tag) / k)
    final_x = 480 - lock_w / 2
    centre_x = 480 - 56
    slide = ease_out(span(now, 3150, 500))
    mx = centre_x + (final_x - centre_x) * slide
    my = 270 - 56
    pack = span(now, 2200, 450)
    if pack > 0:
        mimg = Image.new("RGBA", (round(112 * k * 2), round(112 * k * 2)), (0, 0, 0, 0))
        md = ImageDraw.Draw(mimg)
        size = 112 * k
        off = 56 * k
        draw_mark(md, off, off, size, tile=ease_out(pack), tile_scale=1.6 - 0.6 * ease_back(pack),
                  segs=[ease_out(span(now, 2350 + 150 * i, 250)) for i in range(3)],
                  link=ease_out(span(now, 2850, 250)), pad=ease_back(span(now, 3050, 300)))
        rip = span(now, 3150, 700)
        if 0 < rip < 1:
            rr = 30 * (0.4 + 1.1 * rip) * size / 128
            c = (*rgb(ACCENT), round(204 * (1 - rip)))
            md.ellipse([off + size / 2 - rr, off + size / 2 - rr, off + size / 2 + rr, off + size / 2 + rr], outline=c, width=max(1, round(2 * k)))
        img.paste(mimg, (round(mx * k - off), round(my * k - off)), mimg)

    rise = ease_out(span(now, 3350, 450))
    if rise > 0:
        tx, ty = (final_x + 112 + 24) * k, (270 - 34 + 6 * (1 - rise)) * k
        d.text((tx, ty - 6 * k), "GstPipeStudio", font=f_name, fill=blend(CANVAS, INK, rise))
        d.text((tx + 2 * k, ty + 48 * k), "Design, observe and ship GStreamer pipelines.", font=f_tag, fill=blend(CANVAS, INK_MUTED, rise))
    boot = ease_out(span(now, 3600, 300))
    if boot > 0:
        y = (H - 32 - 2) * k
        d.text((32 * k, y - 26 * k), "Reading the GStreamer registry", font=f_m, fill=blend(CANVAS, INK_MUTED, boot))
        d.rectangle([32 * k, y, (W - 32) * k, y + 2 * k], fill=blend(CANVAS, LINE, boot))
        load = ease_out(span(now, 3600, 1000))
        d.rectangle([32 * k, y, (32 + (W - 64) * load) * k, y + 2 * k], fill=blend(CANVAS, ACCENT, boot))
    return img


def make_gif(path, out_w=720, fps=25, end=4700, hold=1800):
    k = out_w / W
    frames, step = [], 1000 / fps
    t = 0.0
    while t <= end:
        frames.append(frame(t, k * 2).resize((out_w, round(H * k)), Image.LANCZOS))
        t += step
    pal = [f.convert("P", palette=Image.ADAPTIVE, colors=128) for f in frames]
    durations = [round(step)] * (len(pal) - 1) + [hold]
    # No loop block: the intro plays once and rests on its last frame.
    pal[0].save(path, save_all=True, append_images=pal[1:], duration=durations, optimize=True, disposal=1)


def main():
    LOGO.mkdir(parents=True, exist_ok=True)
    svg = mark_svg(SURFACE, LINE, INK, ACCENT)
    (LOGO / "gstpipestudio.svg").write_text(svg)
    (ICONS / "scalable/apps/gstpipestudio.svg").write_text(svg)
    for size in (16, 24, 32, 48, 64, 128, 256, 512):
        render_icon(size).save(ICONS / f"{size}x{size}/apps/gstpipestudio.png", optimize=True)
    make_gif(LOGO / "animation.gif")
    print("brand files written")


if __name__ == "__main__":
    main()
