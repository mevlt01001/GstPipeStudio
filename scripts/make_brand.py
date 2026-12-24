#!/usr/bin/env python3
"""make_brand.py – draws the mark, its icons and the picture a link to the
website is shown with.

Usage: python3 scripts/make_brand.py
Needs Pillow; writes into assets/logo, packaging/icons and docs/media.

The mark: three arcs are three elements linked to a G, the bar is a link that
goes into a pad, and the tile around them is the package that ships.
"""
# SPDX-License-Identifier: MIT

import math
import pathlib

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
LOGO = ROOT / 'assets/logo'
ICONS = ROOT / 'packaging/icons/hicolor'
MEDIA = ROOT / 'docs/media'
FONTS = ROOT / 'site/fonts'

TILE, EDGE, ARCS, GREEN = '#171b1a', '#2a302e', '#e6ebe8', '#6edc9f'

# The mark, in a box of 128 units. Each arc begins at one of these angles and
# runs against the clock.
RADIUS, STROKE, PAD = 34, 11, 9
STARTS = [-40.0, -141.67, -243.33]
SWEEP = 71.67
BAR_START = 15.0  # the bar: a short arc from here to 0, then a line to x = 72

# Pictures are drawn this many times larger and then made smaller.
FINE = 8


def point(angle):
  a = math.radians(angle)
  return 64 + RADIUS * math.cos(a), 64 + RADIUS * math.sin(a)


def arc_path(start, end):
  (x0, y0), (x1, y1) = point(start), point(end)
  return f'M{x0:.2f} {y0:.2f}A{RADIUS} {RADIUS} 0 0 0 {x1:.2f} {y1:.2f}'


def mark_svg():
  line = f'fill="none" stroke-width="{STROKE}" stroke-linecap="round"'
  arcs = ''.join(f'  <path d="{arc_path(s, s - SWEEP)}" {line} '
                 f'stroke="{ARCS}"/>\n' for s in STARTS)
  return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" '
          'width="512" height="512">\n'
          f'  <rect x="2" y="2" width="124" height="124" rx="28" fill="{TILE}"'
          f' stroke="{EDGE}" stroke-width="3"/>\n{arcs}'
          f'  <path d="{arc_path(BAR_START, 0)}H72" {line} stroke="{GREEN}" '
          'stroke-linejoin="round"/>\n'
          f'  <circle cx="64" cy="64" r="{PAD}" fill="{GREEN}"/>\n</svg>\n')


def mark(size):
  """The mark as a picture, size pixels wide."""
  unit = size * FINE / 128
  image = Image.new('RGBA', (size * FINE, size * FINE), (0, 0, 0, 0))
  draw = ImageDraw.Draw(image)
  half = STROKE / 2

  def dot(x, y, r, colour):
    draw.ellipse([(x - r) * unit, (y - r) * unit,
                  (x + r) * unit, (y + r) * unit], fill=colour)

  def arc(start, end, colour):
    out = RADIUS + half
    draw.arc([(64 - out) * unit, (64 - out) * unit,
              (64 + out) * unit, (64 + out) * unit],
             end, start, fill=colour, width=round(STROKE * unit))
    dot(*point(start), half, colour)
    dot(*point(end), half, colour)

  draw.rounded_rectangle([2 * unit, 2 * unit, 126 * unit, 126 * unit],
                         radius=28 * unit, fill=TILE, outline=EDGE,
                         width=max(1, round(3 * unit)))
  for start in STARTS:
    arc(start, start - SWEEP, ARCS)
  arc(BAR_START, 0, GREEN)
  draw.rectangle([72 * unit, (64 - half) * unit,
                  (64 + RADIUS) * unit, (64 + half) * unit], fill=GREEN)
  dot(72, 64, half, GREEN)
  dot(64, 64, PAD, GREEN)
  return image.resize((size, size), Image.LANCZOS)


def social():
  """What a chat or a feed shows beside a link to the website: 1200 x 630."""
  ground, panel, line = '#111214', '#17191c', '#2a2e33'
  text, muted, wire, amber = '#e7e9ec', '#9aa0a8', '#6b717a', '#f2b54a'
  fine = 2
  image = Image.new('RGB', (1200 * fine, 630 * fine), ground)
  draw = ImageDraw.Draw(image)

  def font(name, size):
    return ImageFont.truetype(str(FONTS / f'{name}.woff2'), size * fine)

  def write(x, y, words, name, size, colour, anchor='ls'):
    draw.text((x * fine, y * fine), words, font=font(name, size), fill=colour,
              anchor=anchor)

  big = mark(72 * fine)
  image.paste(big, (72 * fine, 64 * fine), big)
  write(164, 113, 'GstPipeStudio', 'sans-semibold', 38, text)
  write(70, 250, 'GStreamer pipelines', 'sans-semibold', 82, text)
  write(70, 342, 'you can see.', 'sans-semibold', 82, text)

  # A camera that is recorded, and the element that is too slow for it.
  boxes = [('camera', 'v4l2src', 72), ('sharpen', 'my own', 352),
           ('encoder', 'x264enc', 632), ('file', 'filesink', 912)]
  top, width, height = 430, 216, 92
  middle = top + height / 2
  for i, (name, factory, x) in enumerate(boxes):
    slow = i == 1
    draw.rounded_rectangle([x * fine, top * fine, (x + width) * fine,
                            (top + height) * fine], radius=12 * fine,
                           fill=panel, outline=amber if slow else line,
                           width=3 * fine if slow else 2 * fine)
    write(x + 22, top + 40, name, 'sans-semibold', 25, text)
    write(x + 22, top + 70, factory, 'mono-regular', 20, muted)
    if i:
      from_x = boxes[i - 1][2] + width
      draw.line([from_x * fine, middle * fine, x * fine, middle * fine],
                fill=wire, width=4 * fine)
      for at in (from_x, x):
        draw.ellipse([(at - 7) * fine, (middle - 7) * fine,
                      (at + 7) * fine, (middle + 7) * fine], fill=GREEN)
  write(352, top + height + 40, 'too slow: 12 of 30 pictures a second pass',
        'sans-medium', 24, amber)
  return image.resize((1200, 630), Image.LANCZOS)


def main():
  svg = mark_svg()
  (LOGO / 'gstpipestudio.svg').write_text(svg)
  (ICONS / 'scalable/apps/gstpipestudio.svg').write_text(svg)
  for size in (16, 24, 32, 48, 64, 128, 256, 512):
    mark(size).save(ICONS / f'{size}x{size}/apps/gstpipestudio.png',
                    optimize=True)
  social().save(MEDIA / 'social.png', optimize=True)


if __name__ == '__main__':
  main()
