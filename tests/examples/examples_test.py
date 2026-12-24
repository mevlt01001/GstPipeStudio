"""Every pipeline of examples/ says what it is and still works: its title and words, its parameters, and a check of it
with test pictures and sound where a camera, a microphone, a window or a loudspeaker would be.
Usage: examples_test.py <bin folder> <make_fixtures.sh> <examples folder>"""
import glob
import json
import os
import re
import shutil
import sys

from clitest import *

# What stands in for a part this computer may not have.
STAND_INS = {"v4l2src": ("videotestsrc", {"is-live": "true"}), "autoaudiosrc": ("audiotestsrc", {"is-live": "true"}),
             "autovideosink": ("fakesink", {"sync": "true"}), "autoaudiosink": ("fakesink", {"sync": "true"})}
# Waits for somebody else on the network, who is not there: what it holds is looked at, not what flows.
ALONE = {"network-camera", "network-camera-record", "receive-from-the-network"}
COMMENT_WIDTH = 80


def head_of(text):
    """The comment before the pipeline: its title, its words, and what it says of each parameter."""
    lines = []
    for line in text.split("\n"):
        if not line.startswith("#"):
            break
        lines.append(line)
    blocks = [b.split("\n") for b in "\n".join(l[1:].strip() for l in lines).split("\n\n")]
    title = " ".join(blocks[0])
    params = {}
    if len(blocks) > 2:
        params = dict(re.fullmatch(r"([\w-]+): (.+)", l).groups() for l in blocks[2])
    return title, blocks[1] if len(blocks) > 1 else [], params, lines


def with_stand_ins(text):
    for factory, (other, props) in STAND_INS.items():
        text = text.replace(f"factory={factory}\n", "".join([f"factory={other}\n"] + [f"prop.{k}={v}\n" for k, v in props.items()]))
    # A parameter of a camera is none of its stand-in's.
    return re.sub(r"\n\[expose:camera\]\ntarget=[^\n]*\n", "\n", text)


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    files = sorted(glob.glob(os.path.join(sys.argv[3], "*.conf")))
    check(len(files) >= 10, f"only {len(files)} examples found")
    shutil.copy(t.path("av.avi"), t.path("video.mp4"))  # the video they name; decodebin looks into it, not at its name
    titles, skipped = set(), []
    for file in files:
        name = os.path.basename(file)[:-5]
        with open(file) as f:
            text = f.read()
        title, words, params, lines = head_of(text)
        check(title and title not in titles and len(title) <= 50, f"{name}: a short title of its own, not {title!r}")
        titles.add(title)
        check(words, f"{name}: no words under its title")
        check(all(len(l) <= COMMENT_WIDTH for l in lines), f"{name}: a comment line is longer than {COMMENT_WIDTH}")
        check_eq(sorted(params), sorted(re.findall(r"\[expose:([\w-]+)\]", text)), f"{name}: parameters its comment explains")

        code, shown, _ = t.json("gps-edit", "show", file)
        check_eq(code, 0, f"{name}: can be read")
        graph = shown["graph"]
        elements = {e["name"] for e in graph["elements"]}
        linked = {l[end] for l in graph["links"] for end in ("srcElement", "sinkElement")}
        check_eq(linked, elements, f"{name}: elements that are linked")
        missing = [e["factory"] for e in graph["elements"]
                   if e["factory"] not in STAND_INS and "error" in t.json("gps-inspect", "element", e["factory"])[1]]
        if missing or name in ALONE:
            skipped.append(f"{name} ({', '.join(missing) or 'needs the network'})")
            continue
        copy = t.write(name + ".conf", with_stand_ins(text))
        here = os.getcwd()
        os.chdir(t.tmp)  # files are named without a folder
        _, checked, _ = t.json("gps-check", copy)
        os.chdir(here)
        check_eq((checked["status"], checked["message"], checked["complete"]), ("ok", "", True), f"{name}: checked")
    check(len(files) - len(skipped) >= 5, "too few were checked: what this computer has plays more of them")
    print("not checked: " + ("; ".join(skipped) or "none"))
    return finish("examples_test")


sys.exit(main())
