#!/usr/bin/env python3
"""make_brand.py – draws the mark, its icons and the picture a link to the
website is shown with.

Usage: python3 scripts/make_brand.py
Needs CairoSVG and Pillow. The play button and its output pad match the
opening frame of the live logo.
"""
# SPDX-License-Identifier: MIT

import io
import pathlib

import cairosvg
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
LOGO = ROOT / 'assets/logo'
ICONS = ROOT / 'packaging/icons/hicolor'
MEDIA = ROOT / 'docs/media'
FONTS = ROOT / 'site/fonts'

GREEN = '#7ab600'


def mark_svg():
  return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="512" height="512">
  <defs>
    <linearGradient id="tile" x1="0" y1="0" x2="0" y2="1">
      <stop stop-color="#292929"/>
      <stop offset="1" stop-color="#101010"/>
    </linearGradient>
  </defs>
  <rect x="2" y="2" width="124" height="124" rx="28" fill="url(#tile)" stroke="#393939" stroke-width="2"/>
  <path d="M94 40 A39 39 0 1 0 98 80" fill="none" stroke="#ededed" stroke-width="13" stroke-linecap="round"/>
  <path d="M52 48 L80 64 L52 80 Z" fill="{GREEN}" stroke="{GREEN}" stroke-width="5" stroke-linejoin="round"/>
  <circle cx="98" cy="80" r="12.5" fill="{GREEN}"/>
</svg>
"""


def mark(size):
  """Rasterize the same artwork for desktop and link previews."""
  side = 4 * size
  data = cairosvg.svg2png(bytestring=mark_svg().encode(), output_width=side,
                         output_height=side)
  return Image.open(io.BytesIO(data)).resize((size, size), Image.LANCZOS)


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
  (ROOT / 'agent_plugin/gstpipestudio/assets/logo.svg').write_text(svg)
  (ICONS / 'scalable/apps/gstpipestudio.svg').write_text(svg)
  for size in (16, 24, 32, 48, 64, 128, 256, 512):
    mark(size).save(ICONS / f'{size}x{size}/apps/gstpipestudio.png',
                    optimize=True)
  social().save(MEDIA / 'social.png', optimize=True)


if __name__ == '__main__':
  main()
