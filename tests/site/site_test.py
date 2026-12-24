#!/usr/bin/env python3
"""site_test.py – every link of the website leads somewhere, and no page loads
anything from another server: tests/site/site_test.py <build-site>
"""
# SPDX-License-Identifier: MIT

import html.parser
import pathlib
import re
import sys
import urllib.parse

SITE = 'https://mevlt01001.github.io/GstPipeStudio/'
LOADS = {'src', 'poster'}


class Page(html.parser.HTMLParser):
  """The links, what it loads, the names in it, and the text without a tag."""

  def __init__(self, file):
    super().__init__()
    self.links, self.loads, self.names = [], [], set()
    self.doubled, self.unnamed = [], []
    self.feed(file.read_text())

  def handle_starttag(self, tag, attrs):
    given = dict(attrs)
    if 'id' in given:
      if given['id'] in self.names:
        self.doubled.append(given['id'])
      self.names.add(given['id'])
    if tag == 'a' and given.get('href'):
      self.links.append(given['href'])
    if tag == 'link' and given.get('rel') not in ('canonical',):
      self.loads.append(given['href'])
    self.loads += [given[k] for k in LOADS if given.get(k)]
    if tag == 'img' and 'alt' not in given:
      self.unnamed.append(given.get('src'))


def main():
  root = pathlib.Path(sys.argv[1]).resolve()
  pages = {f: Page(f) for f in root.rglob('*.html')}
  wrong = []
  checked = 0
  # The software centres show the window's picture from here.
  package = pathlib.Path(__file__).resolve().parents[2] / 'packaging'
  for told in package.glob('*.metainfo.xml'):
    for to in re.findall(r'<image>(.*?)</image>', told.read_text()):
      checked += 1
      if not (to.startswith(SITE) and (root / to[len(SITE):]).is_file()):
        wrong.append(f'{told.name}: {to} is not on the site')
  for file, page in pages.items():
    where = file.relative_to(root)
    text = file.read_text()
    if '{{' in text:
      wrong.append(f'{where}: something was not filled in')
    wrong += [f'{where}: two parts are named {n}' for n in page.doubled]
    wrong += [f'{where}: the picture {n} has no words' for n in page.unnamed]
    for to in page.loads + page.links:
      checked += 1
      for top in (SITE, '/GstPipeStudio/'):
        if to.startswith(top):
          to = '/' + to[len(top):]
      parts = urllib.parse.urlsplit(to)
      if parts.scheme in ('http', 'https', 'mailto'):
        if to in page.loads:
          wrong.append(f'{where}: loads {to}')
        continue
      path = urllib.parse.unquote(parts.path)
      target = file if not path else (
          root / path.lstrip('/') if path.startswith('/')
          else file.parent / path).resolve()
      if target.is_dir():
        target /= 'index.html'
      if not target.exists():
        wrong.append(f'{where}: {to} is not there')
      elif parts.fragment and target.suffix == '.html' and '=' not in (
          parts.fragment) and parts.fragment not in pages[target].names:
        wrong.append(f'{where}: {to} has no such place')
  print('\n'.join(wrong))
  print(f'{len(pages)} pages, {checked} links, {len(wrong)} wrong')
  sys.exit(bool(wrong))


if __name__ == '__main__':
  main()
