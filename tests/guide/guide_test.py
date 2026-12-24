#!/usr/bin/env python3
"""guide_test.py – the guide in docs/guide says only what is true.

Every link leads somewhere, every program and option it names is there, every
script of the element language is accepted, and every pipeline file is read.

Usage: guide_test.py <folder of the programs> <guide> <examples>
"""
# SPDX-License-Identifier: MIT

import json
import os
import pathlib
import re
import shlex
import subprocess
import sys
import tempfile

programs, guide, examples = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
work = tempfile.TemporaryDirectory(prefix='gps-guide-')
home = pathlib.Path(work.name)
env = dict(os.environ, GPS_USER_DIR=str(home / 'user'), HOME=str(home))
failures = []
checked = 0


def check(ok, words):
  global checked
  checked += 1
  if not ok:
    failures.append(words)
    print(f'FAILED: {words}')


def run(program, *args):
  return subprocess.run([programs / program, *map(str, args)], env=env,
                        stdin=subprocess.DEVNULL, text=True, timeout=120,
                        capture_output=True, check=False)


def answer(program, *args):
  lines = run(program, *args).stdout.strip().splitlines()
  return json.loads(lines[-1]) if lines else {}


def anchor(heading):
  """The name GitHub and the website give a heading."""
  text = re.sub(r'[`*]', '', heading).strip().lower()
  return re.sub(r'[^\w\- ]', '', text).replace(' ', '-')


def anchors(page):
  text = re.sub(r'```.*?```', '', page.read_text(), flags=re.S)
  return {anchor(h) for h in re.findall(r'^#+ (.+)$', text, flags=re.M)}


def check_links(page, text):
  for target in re.findall(r'\]\(([^)]+)\)', re.sub(r'```.*?```', '', text,
                                                    flags=re.S)):
    if re.match(r'https?:', target):
      continue
    path, _, name = target.partition('#')
    if path.startswith('../view/'):
      continue
    if path.startswith('../examples/'):
      example = path.split('/')[2]
      check(not example or (examples / f'{example}.conf').is_file(),
            f'{page.name}: there is no example {example}')
      continue
    to = (page.parent / path).resolve() if path else page
    check(to.is_file(), f'{page.name}: {target} leads nowhere')
    if name and to.is_file():
      check(name in anchors(to), f'{page.name}: {target}: no such heading')


helps = {}


def commands(block):
  """The commands of a code block; one may go over several lines."""
  out, open_line = [], ''
  for line in block.splitlines():
    open_line += line + '\n'
    try:
      shlex.split(open_line, comments=True)
    except ValueError:
      continue
    if not line.endswith('\\'):
      out.append(open_line)
      open_line = ''
  return out


def check_commands(page, text):
  """Programs and their options, in code blocks and in the text."""
  said = re.findall(r'`(gps-[a-z]+[^`]*)`', re.sub(r'```.*?```', '', text,
                                                  flags=re.S))
  for block in re.findall(r'```sh\n(.*?)```', text, flags=re.S):
    said += commands(block)
  for line in said:
    words = shlex.split(line.replace('…', ''), comments=True)
    if not words or not words[0].startswith('gps-'):
      continue
    words = words[:words.index('|')] if '|' in words else words
    name = words[0]
    if name not in helps:
      helps[name] = run(name, '--help').stdout if (programs /
                                                   name).is_file() else None
    check(helps[name] is not None, f'{page.name}: there is no program {name}')
    if not helps[name]:
      continue
    for word in words[1:]:
      if word.startswith('--') and word not in ('--help', '--version'):
        check(word.split('=')[0] in helps[name],
              f'{page.name}: {name} has no {word}')
      if word.startswith('examples/'):
        check((examples.parent / word).is_file(),
              f'{page.name}: there is no {word}')
    if name in ('gps-edit', 'gps-element', 'gps-project', 'gps-inspect',
                'gps-doctor') and words[1:] not in ([], ['--help']):
      command = words[1]
      check(re.search(rf'(^|\s){re.escape(command)}(\s|$)', helps[name]),
            f'{page.name}: {name} has no command {command}')


def port(name, direction, caps):
  return {'name': name, 'direction': direction, 'capsPreset': caps,
          'capsDetail': {'VideoRaw': 'RGBA', 'AudioRaw': 'S16LE',
                         'Any': ''}[caps]}


KINDS = {'frame': ('VideoFilter', 'VideoRaw'),
         'samples': ('AudioFilter', 'AudioRaw'),
         'buffer': ('Transform', 'Any')}


def make_elements():
  for hook, (kind, caps) in KINDS.items():
    definition = {
        'id': f'guide_{hook}', 'longName': f'Guide {hook}', 'archetype': kind,
        'ports': [port('sink', 'Sink', caps), port('src', 'Src', caps)],
        'properties': [{'name': 'amount', 'type': 'Int', 'default': '40',
                        'min': '0', 'max': '255'}]}
    file = home / f'{hook}.json'
    file.write_text(json.dumps(definition))
    made = answer('gps-element', 'new', file)
    check(made.get('status') == 'ok', f'{kind} is not made: {made}')


def dedent(block):
  lines = block.splitlines()
  first = len(lines[0]) - len(lines[0].lstrip()) if lines else 0
  return '\n'.join(line[first:] for line in lines) + '\n'


def check_scripts(page, text):
  for block in re.findall(r'^ *```python\n(.*?)^ *```', text,
                          flags=re.S | re.M):
    script = dedent(block)
    hook = re.search(r'^on (\w+)\(', script, flags=re.M)
    if not hook:
      continue
    file = home / 'script.gps'
    file.write_text(script)
    said = answer('gps-element', 'set-script', f'guide_{hook[1]}', file)
    problems = [p.get('message') for p in said.get('problems', [])]
    check(said.get('status') == 'ok' and not problems,
          f'{page.name}: the language refuses "{script.splitlines()[0]} …": '
          f'{problems or said.get("message")}')


def check_files(page, text):
  """Whole pipeline files are read, and written back the same."""
  for block in re.findall(r'```ini\n(\[gstpipestudio\].*?)```', text,
                          flags=re.S):
    file = home / 'shown.conf'
    file.write_text(block)
    said = answer('gps-check', file)
    check(said.get('status') == 'ok',
          f'{page.name}: the file shown does not play: {said}')


make_elements()
pages = sorted(guide.glob('*.md'))
check(len(pages) >= 10, 'the guide has its pages')
index = (guide / 'README.md').read_text()
for page in pages:
  text = page.read_text()
  check(text.startswith('# '), f'{page.name} begins with its title')
  if page.name != 'README.md':
    check(f'({page.name})' in index, f'README.md does not name {page.name}')
  check_links(page, text)
  check_commands(page, text)
  check_scripts(page, text)
  check_files(page, text)

print(f'{checked} checks of {len(pages)} pages, {len(failures)} failed')
sys.exit(1 if failures else 0)
