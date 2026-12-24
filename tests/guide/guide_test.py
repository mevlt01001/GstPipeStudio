#!/usr/bin/env python3
"""guide_test.py – the guide in docs/guide says only what is true.

Every command in it is run, page by page, as somebody would who has just
installed the package: in a home folder of its own, with a stand-in for the
video window. NOT_RUN lists those that cannot be, and why; of them the program,
its options and an example's parameters are looked up, as of the command a
service file starts. Every link leads somewhere, every script of the
element language is accepted, and every pipeline file plays.

Usage: guide_test.py <folder of the programs> <guide> <examples>
                     <folder of libgstgpsconf.so>
"""
# SPDX-License-Identifier: MIT

import concurrent.futures
import json
import os
import pathlib
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile

# The beginning of a command that is not run here, and why.
NOT_RUN = {
    'sudo ': 'it changes the computer: tests/package installs the package, '
             'uses it and takes it off again on a clean Ubuntu',
    'gstpipestudio': 'it is the window, which has tests of its own',
    'gst-launch-1.0 v4l2src ': 'it needs a camera',
    'gps-run examples/webcam.conf': 'it needs a camera; tests/examples plays '
                                    'it with a stand-in for one',
    'gps-run examples/network-camera': 'it needs a camera in the network',
}
# They play until somebody presses Ctrl+C; that is done here after a while.
PLAYERS = ('gps-run', 'gps-monitor', 'gst-launch-1.0', 'python3 page.py')
PLAY_SECONDS = 4

programs, guide, examples, plugin = (pathlib.Path(a).resolve()
                                     for a in sys.argv[1:5])
work = tempfile.TemporaryDirectory(prefix='gps-guide-')
home = pathlib.Path(work.name)
env = {k: v for k, v in os.environ.items()
       if not k.startswith(('GPS_', 'XDG_'))
       and k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
env.update(HOME=str(home), PATH=f'{programs}:{env["PATH"]}',
           # As the package has it, where GStreamer looks by itself.
           GST_PLUGIN_PATH=f'{plugin}:{env.get("GST_PLUGIN_PATH", "")}',
           # What autovideosink takes in place of a window.
           GST_PLUGIN_FEATURE_RANK='fakevideosink:MAX')
failures = []
used = set()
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
  out, open_line, until = [], '', None
  for line in block.splitlines():
    open_line += line + '\n'
    if until:
      until = until if line != until else None
    elif here := re.search(r"<<'(\w+)'$", line):
      until = here[1]
    if until:
      continue
    try:
      shlex.split(open_line, comments=True)
    except ValueError:
      continue
    if not line.endswith('\\'):
      out.append(open_line.strip())
      open_line = ''
  return [c for c in out if c]


def check_named(page, command):
  """The program, options and parameters of a command that is not run."""
  words = shlex.split(command.replace('…', ''), comments=True)
  name = pathlib.Path(words[0]).name
  if not name.startswith('gps-'):
    return
  if name not in helps:
    helps[name] = run(name, '--help').stdout if (programs /
                                                 name).is_file() else None
  check(helps[name] is not None, f'{page.name}: there is no program {name}')
  takes = None  # what the example it is about calls its parameters
  for word in words[1:] if helps[name] else []:
    given, is_value, _ = word.partition('=')
    if word.startswith('--'):
      check(given in helps[name], f'{page.name}: {name} has no {given}')
    elif word.startswith('examples/'):
      file = examples.parent / word
      check(file.is_file(), f'{page.name}: there is no {word}')
      takes = re.findall(r'^\[expose:(.+)\]$', file.read_text(),
                         flags=re.M) if file.is_file() else None
    elif is_value and takes is not None:
      check(given in takes, f'{page.name}: that example has no {given}, it '
                            f'takes {", ".join(takes)}: "{command}"')


def wrong(command, code, stopped, out, err):
  """Why a command did not do what a reader expects; '': it did."""
  if not command.startswith('gps-') or '|' in command:
    bad = re.search(r'^(ERROR|WARNING: erroneous|\S*Error\b).*', err, flags=re.M)
    return bad[0] if bad else '' if stopped or code == 0 else f'exit {code}'
  try:
    said = json.loads(out.strip().splitlines()[-1])
  except (ValueError, IndexError):  # a drawing, a help
    return '' if code == 0 else f'exit {code}'
  told = said.get('error') or said.get('message') or ''
  if ' is not installed' in told:  # so it says; DeepStream seldom is
    print(f'not run to its end: "{command}": {told}')
    return ''
  if 'error' in said or said.get('ok') is False:
    return out
  if said.get('status') in ('interrupted', 'timeout'):
    return said['message']
  if said.get('status') not in (None, 'ok', 'eos'):
    return out
  return '' if code == 0 else f'exit {code}'


def play(command, place, given):
  """Runs one command in a folder; (why it is wrong or '', what it said)."""
  command = command.replace('/usr/share/gstpipestudio/examples',
                            str(programs.parent / 'examples'))
  if command.startswith('export '):
    said = subprocess.run(['bash', '-c', f'{command}\nenv -0'], env=given,
                          cwd=place, capture_output=True, text=True, check=True)
    given.update(v.split('=', 1) for v in said.stdout.split('\0') if v)
    return '', ''
  p = subprocess.Popen(['bash', '-c', command], env=given, cwd=place,
                       stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, text=True,
                       start_new_session=True)
  stopped = False
  try:
    player = command.startswith(PLAYERS)
    out, err = p.communicate(timeout=PLAY_SECONDS if player else 100)
  except subprocess.TimeoutExpired:
    stopped = True
    os.killpg(p.pid, signal.SIGINT)
    try:
      out, err = p.communicate(timeout=20)
    except subprocess.TimeoutExpired:
      os.killpg(p.pid, signal.SIGKILL)
      p.communicate()
      return 'it does not end', ''
  return wrong(command, p.returncode, stopped, out, err), out


def has_gi():
  """Whether Python knows GStreamer here."""
  ask = 'import gi; gi.require_version("Gst", "1.0")'
  return subprocess.run(['python3', '-c', ask], capture_output=True,
                        check=False).returncode == 0


def run_page(page):
  """What the page says to type, in its order, in a folder of its own."""
  text = page.read_text()
  place = home / page.stem
  place.mkdir()
  if page.stem != 'install':  # which says how to get them
    shutil.copytree(examples, place / 'examples')
  # What a reader has by then: a pipeline, and the one drawn in the window.
  shutil.copy(examples / 'four-in-one.conf', place / 'pipeline.conf')
  if page.stem == 'first-pipeline':
    run('gps-import', '--output', place / 'grey.conf',
        'videotestsrc ! videobalance saturation=0 ! videoconvert ! '
        'autovideosink')
  given, said = dict(env), ''
  for kind, block, inline in re.findall(
      r'^ *```(\w*)\n(.*?)^ *```|`((?:gps|gst)-[^`\n]*)`', text,
      flags=re.S | re.M):
    todo = commands(block) if kind == 'sh' else [inline] if inline else []
    if kind == 'json' and (place / 'plugin.json').is_file():
      # "Change the copy": what the page shows, put into it.
      definition = json.loads((place / 'plugin.json').read_text())
      definition.update(json.loads('{' + block + '}'))
      (place / 'plugin.json').write_text(json.dumps(definition))
    if kind == 'python' and 'import gi' in block:
      if has_gi():
        (place / 'page.py').write_text(block)
        todo = ['python3 page.py']
      else:
        print(f'not run: the Python lines of {page.name}: Python does not '
              'know GStreamer here (python3-gi, gir1.2-gstreamer-1.0)')
    if kind == 'ini':
      for command in re.findall(r'^ExecStart=(.+)$', block, flags=re.M):
        check_named(page, command)
    for command in todo:
      begins = [b for b in NOT_RUN if command.startswith(b)]
      used.update(begins)
      # A program's name alone, or with "…", speaks of it: nothing to type.
      if begins or ' ' not in command or '…' in command:
        check_named(page, command)
        continue
      why, out = play(command, place, given)
      check(not why, f'{page.name}: "{command}": {why}')
      said += out
  # What it promises to say.
  for quote in re.findall(r'^> \*\*(.+?)\*\*$', text, flags=re.M):
    check(quote in said, f'{page.name}: nothing says "{quote}"')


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
    file = home / f'{page.stem}.gps'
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
    file = home / f'{page.stem}.conf'
    file.write_text(block)
    said = answer('gps-check', file)
    check(said.get('status') == 'ok',
          f'{page.name}: the file shown does not play: {said}')


def check_script_line(text):
  """The line a script asks with says no to what gps-run does not play."""
  line = re.search(r'^gps-check pipeline\.conf \| .*$', text, flags=re.M)
  for name, pipeline in (('free', 'videotestsrc ! videoconvert'),
                         ('part', 'videoconvert ! videoscale')):
    place = home / name
    place.mkdir()
    run('gps-import', '--output', place / 'pipeline.conf', pipeline)
    code = line and subprocess.run(['bash', '-c', line[0]], env=env, cwd=place,
                                   capture_output=True, timeout=60,
                                   check=False).returncode
    check(code == 1, f'commands.md: "{pipeline}" passes a script\'s check')


run('gps-inspect', 'version')  # GStreamer looks through its plugins once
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
  check_scripts(page, text)
  check_files(page, text)
with concurrent.futures.ThreadPoolExecutor(4) as pool:
  list(pool.map(run_page, pages))
check_script_line((guide / 'commands.md').read_text())
for begin, why in NOT_RUN.items():
  check(begin in used, f'no page has "{begin}" any more: {why}')

print(f'{checked} checks of {len(pages)} pages, {len(failures)} failed')
sys.exit(1 if failures else 0)
