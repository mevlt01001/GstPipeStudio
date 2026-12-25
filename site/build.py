#!/usr/bin/env python3
"""build.py – makes the website out of the guide, the examples and this folder.

Usage: site/build.py <viewer.wasm> [<output folder>]    (build-site/ otherwise)
GPS_RELEASED=v0.3.1 is the newest release: the pages say so where it is older
than what they are about.

viewer/build.sh makes viewer.wasm, which draws the pictures here too. Needs
Python's markdown package and node; no GStreamer and nothing of the program
built. No page loads anything from another server.
"""
# SPDX-License-Identifier: MIT

import html
import json
import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys

import markdown

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
SITE = 'https://mevlt01001.github.io/GstPipeStudio/'
CODE = 'https://github.com/mevlt01001/GstPipeStudio/blob/main/'
TITLE = 'GstPipeStudio'

GUIDE = [
    ('Begin', ['install', 'first-pipeline']),
    ('Do something with it', ['from-gst-launch', 'cameras', 'problems', 'slow',
                              'use-it', 'own-element', 'deepstream', 'ai']),
    ('Look something up', ['words', 'commands', 'language', 'file']),
]

# The gallery's order: from what everybody can try to what one looks for.
EXAMPLES = [
    'webcam', 'webcam-record', 'play-a-video', 'smaller-video',
    'time-on-the-picture', 'picture-in-picture', 'four-in-one',
    'picture-every-second', 'network-camera', 'network-camera-record',
    'send-over-the-network', 'receive-from-the-network', 'live-on-a-web-page',
    'record-the-microphone', 'find-the-slow-one',
]


class Example:
  """An example's words and parameters, and what the viewer makes of it."""

  def __init__(self, name):
    self.name = name
    self.text = (REPO / 'examples' / f'{name}.conf').read_text()
    notes = [line[1:].strip() for line in
             self.text.split('\n\n')[0].splitlines()]
    self.title = notes[0]
    parts = '\n'.join(notes[1:]).strip().split('\n\n')
    self.words = parts[0].replace('\n', ' ')
    self.parameters = [line.split(': ', 1) for line in
                       '\n'.join(parts[1:]).splitlines() if ': ' in line]
    self.picture = self.launch = ''

  def command(self):
    """How it is run, with its first parameter as an example."""
    given = []
    if self.parameters:
      name, words = self.parameters[0]
      element, prop = re.search(
          rf'^\[expose:{name}\]\ntarget=(.+)\.(.+)$', self.text, re.M).groups()
      part = self.text.split(f'[element:{element}]')[1].split('\n\n')[0]
      value = (re.search(rf'^prop\.{prop}=(.+)$', part, re.M) or
               re.search(r'(/[\w/]+)', words))
      given = [f'{name}={shlex.quote(value[1])}']
    return ' '.join(['gps-run', f'{self.name}.conf', *given])


def drawn(wasm, texts):
  """The viewer's answer to each text."""
  answers = json.loads(subprocess.run(
      ['node', str(HERE / 'viewer/draw.mjs'), wasm], input=json.dumps(texts),
      text=True, check=True, capture_output=True).stdout)
  for text, answer in zip(texts, answers):
    if 'error' in answer:
      raise SystemExit(f'the viewer does not read {text!r}: {answer["error"]}')
  return answers


STYLE = re.compile(r'<style>\n?(.*?)</style>\n?', re.S)


def inline(svg):
  """A picture as a part of a page, which has its style (page_style) and its
  ground."""
  svg = STYLE.sub('', svg, count=1)
  svg = re.sub(r'<rect class="paper"[^>]*/>\n?', '', svg, count=1)
  return svg.replace('<svg ', '<svg class="pipeline" ', 1)


def page_style(svg):
  """The picture's own style for a page: only for pictures, and dark where the
  page is, which may be chosen on it."""
  def scoped(rules, at):
    return re.sub(r'([^{}]+)\{([^{}]*)\}', lambda m: ','.join(
        f'{at}svg.pipeline {name.strip()}' for name in m[1].split(',')) +
        '{' + m[2] + '}\n', rules)
  style = STYLE.search(svg)[1]
  light, dark = re.fullmatch(
      r'(.*?)@media\(prefers-color-scheme:dark\)\{(.*)\}\s*', style,
      re.S).groups()
  return (scoped(light, '') + '@media screen and (prefers-color-scheme:dark){' +
          scoped(dark, ':root:not([data-theme="light"]) ') + '}@media screen{' +
          scoped(dark, ':root[data-theme="dark"] ') + '}')


def fill(text, values):
  def one(match):
    key = match[1]
    if key not in values:
      raise SystemExit(f'nothing is known of {{{{{key}}}}}')
    return values[key]
  return re.sub(r'\{\{([^{}]+)\}\}', one, text)


class Site:

  def __init__(self, wasm, out):
    self.out = out
    self.wasm = wasm
    self.examples = {n: Example(n) for n in EXAMPLES}
    every = list(self.examples.values())
    self.first = (HERE / 'parts/first.txt').read_text().strip()
    *answers, first = drawn(wasm, [e.text for e in every] + [self.first])
    for example, answer in zip(every, answers):
      example.picture, example.launch = answer['svg'], answer['launch']
    self.first_picture = first['svg']
    self.first_link = first['link'][first['link'].index('#'):]
    self.not_yet = not_yet()
    left = {f.stem for f in (REPO / 'examples').glob('*.conf')} - set(EXAMPLES)
    if left:
      raise SystemExit(f'no place in the gallery: {", ".join(sorted(left))}')
    self.layout = (HERE / 'layout.html').read_text()
    self.pages = []

  def write(self, path, title, description, content, kind='text'):
    """A page at path ('' or 'guide/slow/'). '404.html' is shown at every
    address that is none, so its links begin at the top."""
    lost = path.endswith('.html')
    root = ('/' + SITE.split('/', 3)[3] if lost else
            '../' * path.count('/') or './')
    values = {'root': root, 'site': SITE, 'url': SITE + path, 'kind': kind,
              'title': html.escape(title),
              'description': html.escape(description),
              'scripts': (f'<script defer src="{root}view.js"></script>\n'
                          if kind in ('first', 'viewer') else '')}
    for place in ('guide', 'examples', 'view'):
      here = path.startswith(place + '/')
      values[f'at-{place}'] = ' aria-current="page"' if here else ''
    values['content'] = fill(content, {**values, **self.made()})
    file = self.out / path if lost else self.out / path / 'index.html'
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(fill(self.layout, values))
    if not lost:
      self.pages.append(path)

  def made(self):
    values = {'examples': str(len(self.examples)),
              'first': html.escape(self.first),
              'first-picture': inline(self.first_picture),
              'first-link': html.escape(self.first_link),
              'not-yet': self.not_yet}
    for file in (HERE / 'parts').glob('*'):
      values[f'file:{file.name}'] = html.escape(file.read_text().rstrip())
    text = (HERE / 'index.html').read_text()
    for names in re.findall(r'\{\{gallery:([^{}]+)\}\}', text):
      values[f'gallery:{names}'] = self.gallery(names.split(','), './')
    return values

  def gallery(self, names, root):
    out = []
    for name in names:
      e = self.examples[name]
      picture = inline(e.picture)
      out.append(
          f'<li><a href="{root}examples/{name}/"><span class="shot canvas">'
          f'{picture}</span><b>{html.escape(e.title)}</b>'
          f'<span>{html.escape(e.words)}</span></a></li>')
    return f'<ul class="gallery">{"".join(out)}</ul>'

  # ---- the guide

  def guide_side(self, here, titles, root):
    out = []
    for group, names in GUIDE:
      out.append(f'<p>{group}</p><ul>')
      for name in names:
        at = ' aria-current="page"' if name == here else ''
        out.append(f'<li><a href="{root}guide/{name}/"{at}>{titles[name]}</a>')
      out.append('</ul>')
    return f'<nav class="side" aria-label="The guide">{"".join(out)}</nav>'

  def prose(self, text, root):
    """Markdown as the guide writes it, its links as the website has them."""
    body = markdown.markdown(
        text, extensions=['fenced_code', 'tables', 'toc', 'sane_lists'],
        extension_configs={'toc': {'slugify': slug}})

    def link(match):
      to = match[1]
      if re.match(r'(https?:|#|mailto:)', to):
        return match[0]
      if to.startswith('../development/'):
        return f'href="{CODE}docs/{to[3:]}"'
      if to.startswith('../'):
        return f'href="{root}{to[3:]}"'
      page, _, name = to.partition('#')
      page = page.removesuffix('.md')
      page = '' if page == 'README' else page + '/'
      return f'href="{root}guide/{page}{"#" + name if name else ""}"'

    body = re.sub(r'href="([^"]*)"', link, body)
    body = re.sub(r'<table>.*?</table>', r'<div class="wide">\g<0></div>',
                  body, flags=re.S)
    return re.sub(r'<pre><code(?: class="language-(\w+)")?>(.*?)</code></pre>',
                  lambda m: code(m[2], m[1]), body, flags=re.S)

  def guide(self):
    folder = REPO / 'docs' / 'guide'
    order = [n for _, names in GUIDE for n in names]
    there = {f.stem for f in folder.glob('*.md')} - {'README'}
    if there != set(order):
      raise SystemExit(f'the guide and its order differ: {there ^ set(order)}')
    texts = {n: (folder / f'{n}.md').read_text() for n in order}
    titles = {n: re.match(r'# (.+)', t)[1] for n, t in texts.items()}
    for i, name in enumerate(order):
      root = '../../'
      body = self.prose(texts[name], root)
      before = order[i - 1] if i else None
      after = order[i + 1] if i + 1 < len(order) else None
      ends = ''.join(
          f'<a href="{root}guide/{n}/">{arrow.format(titles[n])}</a>'
          if n else '<span></span>'
          for n, arrow in ((before, '← {}'), (after, '{} →')))
      first = re.search(r'<p>(.*?)</p>', body, flags=re.S)[1]
      if name == 'install':
        body = body.replace('</h1>', '</h1>' + self.not_yet, 1)
      self.write(
          f'guide/{name}/', f'{titles[name]} · {TITLE}', plain(first),
          f'<div class="page"><article class="prose">{literal(body)}'
          f'<nav class="next" aria-label="The next page">{ends}</nav>'
          f'</article>{self.guide_side(name, titles, root)}</div>')
    body = self.prose((folder / 'README.md').read_text(), '../')
    self.write('guide/', f'The guide · {TITLE}',
               'How to build, check, measure and ship GStreamer pipelines.',
               f'<div class="page"><article class="prose">{literal(body)}'
               f'</article>{self.guide_side("", titles, "../")}</div>')

  # ---- the examples

  def gallery_pages(self):
    self.write(
        'examples/', f'GStreamer examples that work · {TITLE}',
        'GStreamer pipelines for cameras, recording, the network and more, '
        'each with its picture, its parameters and its gst-launch line.',
        '<div class="hero" style="padding-bottom:0"><h1 style="font-size:'
        'clamp(2.2rem,5vw,3.6rem)">Examples</h1><p class="lead">Pipelines '
        'that work as they are. Each says what it does, which values are '
        'yours to change, and what it is as a gst-launch line. In the program '
        'they are under Help &gt; Open an Example.</p></div>'
        '<div class="story">' + literal(self.gallery(EXAMPLES, '../')) +
        '</div>')
    for name, e in self.examples.items():
      values = ''.join(
          f'<tr><td><code>{html.escape(k)}</code></td>'
          f'<td>{html.escape(v)}</td></tr>' for k, v in e.parameters)
      table = ('<h2>Yours to change</h2><div class="wide"><table><tbody>'
               f'{values}</tbody></table></div>') if values else ''
      self.write(
          f'examples/{name}/', f'{e.title} with GStreamer · {TITLE}', e.words,
          '<div class="page" style="display:block"><article class="prose" '
          'style="max-width:none">'
          f'<p style="margin:0"><a href="../">All examples</a></p>'
          f'<h1>{html.escape(e.title)}</h1>'
          f'<p style="max-width:45em">{html.escape(e.words)}</p>'
          f'<div class="drawn canvas">{literal(inline(e.picture))}</div>'
          f'<div style="max-width:52em">{table}'
          '<h2>In a terminal</h2>'
          + literal(code(html.escape(e.command()), 'sh')) +
          '<p>Or with GStreamer alone:</p>'
          + literal(code(html.escape(e.launch.strip()), 'sh')) +
          '<h2>In the window</h2><p>Help &gt; Open an Example, or take '
          f'<a href="{name}.conf" download>{name}.conf</a> and drop it on the '
          f'window. <a href="../../view/#example={name}">Look at it in the '
          'viewer</a>.</p></div></article></div>')
      (self.out / 'examples' / name / f'{name}.conf').write_text(e.text)

  # ---- the rest

  def files(self):
    for name in ('site.js', 'view.js'):
      shutil.copy(HERE / name, self.out / name)
    some = next(iter(self.examples.values()))
    # First the picture's own, so that a page can say otherwise.
    (self.out / 'style.css').write_text(
        page_style(some.picture) + (HERE / 'style.css').read_text())
    shutil.copytree(HERE / 'fonts', self.out / 'fonts', dirs_exist_ok=True)
    media = self.out / 'media'
    media.mkdir(exist_ok=True)
    shutil.copy(REPO / 'assets/logo/gstpipestudio.svg', media / 'mark.svg')
    if (REPO / 'docs/media').is_dir():
      for file in (REPO / 'docs/media').glob('*.*'):
        if file.suffix in ('.png', '.webp', '.mp4', '.svg'):
          shutil.copy(file, media)
    shutil.copy(self.wasm, self.out / 'viewer.wasm')
    (self.out / 'examples.json').write_text(json.dumps(
        {n: {'title': e.title, 'text': e.text, 'launch': e.launch}
         for n, e in self.examples.items()}))
    (self.out / '.nojekyll').touch()
    (self.out / 'sitemap.xml').write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<urlset '
        'xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' +
        ''.join(f'<url><loc>{SITE}{p}</loc></url>\n' for p in self.pages) +
        '</urlset>\n')

  def build(self):
    self.write('', f'{TITLE}: GStreamer pipelines you can see',
               'Build GStreamer pipelines by dragging, see which link does not '
               'fit and which element is slow, and ship the result as a '
               'library. Free, for Linux.',
               (HERE / 'index.html').read_text(), 'first')
    self.guide()
    self.gallery_pages()
    self.write('view/', f'GStreamer pipeline viewer · {TITLE}',
               'Paste a gst-launch line and see the pipeline. It is drawn in '
               'your browser; nothing is sent.',
               (HERE / 'view.html').read_text(), 'viewer')
    self.write('404.html', f'No such page · {TITLE}',
               'There is no page at this address.',
               '<div class="hero"><h1>There is no page here</h1>'
               '<p class="lead">The address may be an old one. '
               '<a href="{{root}}guide/">The guide</a>, '
               '<a href="{{root}}examples/">the examples</a> and '
               '<a href="{{root}}view/">the viewer</a> are where they '
               'were.</p></div>')
    self.files()
    print(f'{len(self.pages)} pages in {self.out}')


def slug(value, separator):
  """The names GitHub gives headings, so that one link serves both."""
  text = re.sub(r'[^\w\- ]', '', value.strip().lower())
  return text.replace(' ', separator)


def plain(text):
  text = html.unescape(re.sub(r'<[^>]+>', '', text)).replace('\n', ' ')
  return text if len(text) < 158 else text[:155].rsplit(' ', 1)[0] + ' …'


def not_yet():
  """What is said while the version of these pages cannot be downloaded."""
  about = re.search(r'^project\(GstPipeStudio VERSION ([\d.]+)',
                    (REPO / 'CMakeLists.txt').read_text(), re.M)[1]
  newest = os.environ.get('GPS_RELEASED', '').strip().removeprefix('v')
  parts = [[int(n) for n in v.split('.')] for v in (newest or about, about)]
  if parts[0] >= parts[1]:
    return ''
  return (f'<p class="notyet">Version {about.removesuffix(".0")}, which these '
          'pages are about, is not out yet. Today\'s package is '
          f'{html.escape(newest)}: it lacks most of what they show.</p>')


def literal(text):
  """Text that is no template, however it looks."""
  return text.replace('{{', '&#123;&#123;')


def code(text, language):
  """Code with its notes and texts coloured. text is escaped already."""
  if language in ('sh', 'python', 'ini', 'cpp'):
    note = r'//[^\n]*' if language == 'cpp' else r'(?<![\w$&])#[^\n]*'
    text = re.sub(rf'({note})|(&quot;[^\n]*?&quot;)',
                  lambda m: f'<span class="{"c" if m[1] else "s"}">{m[0]}'
                  '</span>', text)
  return f'<div class="code"><pre>{text.rstrip()}</pre></div>'


def main():
  if len(sys.argv) < 2:
    raise SystemExit(__doc__)
  out = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else REPO / 'build-site')
  out.mkdir(parents=True, exist_ok=True)
  Site(sys.argv[1], out).build()


if __name__ == '__main__':
  main()
