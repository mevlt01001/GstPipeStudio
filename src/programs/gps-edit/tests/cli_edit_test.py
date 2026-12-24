"""gps-edit: a document made and changed from the command line.   cli_edit_test.py <gps-edit>"""
import json
import os
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from clitest import at_terminal

GPS_EDIT = sys.argv[1]
failed = []


def check(ok, what):
    if not ok:
        failed.append(what)
        print("FAIL", what)


def run(*args, stdin=None):
    p = subprocess.run([GPS_EDIT, *args], input=stdin, capture_output=True, text=True, timeout=60,
                       env={**os.environ, "GPS_USER_DIR": user})
    lines = p.stdout.strip().splitlines()
    check(len(lines) == 1, f"one JSON line from {args[:2]}: {p.stdout!r} {p.stderr!r}")
    return p.returncode, json.loads(lines[-1]) if lines else {}


with tempfile.TemporaryDirectory() as tmp:
    user = os.path.join(tmp, "user")  # not the real user's folders
    doc = os.path.join(tmp, "a.conf")

    print("-- the operations it takes are the MCP's")
    code, ops = run("operations")
    names = [o["name"] for o in ops["operations"]]
    check(code == 0 and "add_element" in names and "connect" in names, f"operations: {names}")

    print("-- new, then not over a file")
    code, made = run("new", doc)
    check(code == 0 and made["ok"] and made["path"] == doc and made["graph"]["elements"] == [], f"new: {made}")
    code, again = run("new", doc)
    check(code == 1 and not again["ok"] and "already" in again["error"], f"new over a file: {again}")

    print("-- edit: in order, written; ids name what the call made")
    ops = [{"op": "add_element", "factory": "videotestsrc", "id": "s", "props": {"num-buffers": 5}},
           {"op": "add_element", "factory": "fakesink", "id": "k"},
           {"op": "connect", "src": "s", "sink": "k", "caps": "video/x-raw"}]
    code, edited = run("edit", doc, json.dumps(ops))
    check(code == 0 and edited["created"] == ["videotestsrc_0", "fakesink_1"] and not edited["modified"],
          f"edit: {edited}")
    code, shown = run("show", doc)
    check(code == 0 and len(shown["graph"]["elements"]) == 2 and len(shown["graph"]["links"]) == 1,
          f"show: {shown}")

    print("-- an id is gone with its command: the names there are")
    ball = {"op": "set_property", "element": "s", "property": "pattern", "value": "ball"}
    code, gone = run("edit", doc, json.dumps([ball]))
    check(code == 1 and gone["error"] == "op[0] set_property: there is no element named s. "
          "The file has these: videotestsrc_0, fakesink_1", f"another name: {gone}")
    empty = os.path.join(tmp, "empty.conf")
    run("new", empty)
    code, gone = run("edit", empty, json.dumps([ball]))
    check(code == 1 and gone["error"].endswith("named s. The file has none yet"), f"no names: {gone}")

    print("-- view, box, layout: what the document shows")
    code, view = run("view", doc)
    boxes = {b["id"]: b for b in view.get("boxes", [])}
    check(code == 0 and list(boxes) == ["videotestsrc_0", "fakesink_1"] and
          [p["direction"] for p in boxes["videotestsrc_0"]["pads"]] == ["src"], f"view: {view}")
    code, box = run("box", doc, "videotestsrc_0")
    check(code == 0 and box["kind"] == "element" and box["factory"]["factory"] == "videotestsrc" and
          box["values"] == {"num-buffers": "5"}, f"box: {box}")
    code, none = run("box", doc, "nobox")
    check(code == 1 and "no box nobox" in none["error"], f"no box: {none}")
    code, link = run("link", doc, "videotestsrc_0", "src")
    check(code == 0 and link["kind"] == "link" and link["caps"] == "video/x-raw" and "fakesink_1" in link["title"],
          f"link: {link}")
    code, nolink = run("link", doc, "fakesink_1", "src")
    check(code == 1 and "no link" in nolink["error"], f"no link: {nolink}")
    code, flows = run("flows", doc)
    carried = flows["links"][0]
    check(code == 0 and flows["complete"] and carried["sink"] == "fakesink_1" and carried["caps"].startswith("video/x-raw")
          and "×" in carried["words"][0], f"flows: {flows}")
    code, after = run("after", doc, "videotestsrc_0", "src")
    check(code == 0 and "videoconvert" in after["factories"] and "audioconvert" not in after["factories"], f"after: {after}")
    check(run("after", doc, "videotestsrc_0", "nosuch")[0] == 1, "no such pad")
    code, laid = run("layout", doc, '{"videotestsrc_0": {"width": 300, "height": 50}}')
    at = {b["id"]: b for b in laid.get("boxes", [])}
    check(code == 0 and at["videotestsrc_0"]["width"] == 300 and at["fakesink_1"]["width"] == 180 and
          at["fakesink_1"]["x"] >= at["videotestsrc_0"]["x"] + 300, f"layout: {laid}")
    code, laid = run("layout", doc, '{"fakesink_1": {"x": 900, "y": 70}}')
    at = {b["id"]: b for b in laid.get("boxes", [])}
    check(code == 0 and (at["fakesink_1"]["x"], at["fakesink_1"]["y"]) == (900, 70) and
          at["videotestsrc_0"]["x"] + 180 <= 900 and at["videotestsrc_0"]["y"] == 70, f"one stays: {laid}")
    sizes = json.dumps({"videotestsrc_0": {"width": 200, "height": 80, "pads": {"src": 60}},
                        "fakesink_1": {"width": 200, "height": 60, "pads": {"sink": 40}}})
    code, laid = run("layout", doc, sizes)
    way = laid["links"][0]["way"] if code == 0 else []
    check(len(way) == 2 and way[0][1] == way[1][1] and laid["links"][0]["srcPad"] == "src", f"straight: {laid}")
    code, laid = run("layout", doc, "--width", "300", sizes)
    at = {b["id"]: b for b in laid.get("boxes", [])}
    check(code == 0 and at["fakesink_1"]["x"] == at["videotestsrc_0"]["x"] and
          at["fakesink_1"]["y"] >= at["videotestsrc_0"]["y"] + 80 and len(laid["links"][0]["way"]) == 6,
          f"a row below: {laid}")
    check(run("layout", doc, "--width")[0] == 2 and run("layout", doc, "--width", "wide")[0] == 2, "a number")
    code, part = run("part", doc, "videotestsrc_0", "fakesink_1")
    other = os.path.join(tmp, "b.conf")
    run("new", other)
    code, pasted = run("edit", other, "-", stdin=json.dumps([{"op": "add_part", "text": part.get("text", "")}]))
    check(code == 0 and len(pasted["created"]) == 2 and pasted["graph"]["links"][0]["caps"] == "video/x-raw",
          f"part of one, into another: {pasted}")
    check(run("part", doc, "nobox")[0] == 1, "no such box")
    code, _ = run("layout", doc, "[1]")
    check(code == 2, "sizes are an object")

    print("-- from stdin; one that cannot be done leaves the file as it was")
    before = open(doc).read()
    code, bad = run("edit", doc, "-", stdin=json.dumps(
        [{"op": "remove_element", "element": "fakesink_1"}, {"op": "add_element", "factory": "nosuchfactory"}]))
    check(code == 1 and "op[1] add_element" in bad["error"], f"refused: {bad}")
    check(open(doc).read() == before, "the file is as it was")
    code, removed = run("edit", doc, "-", stdin='[{"op":"remove_element","element":"fakesink_1"}]')
    check(code == 0 and len(removed["graph"]["elements"]) == 1, f"from stdin: {removed}")

    print("-- versions: what each save went over, and what it did; back to one")
    code, versions = run("versions", doc)
    check(code == 0 and versions["versions"][0]["then"] == "removed fakesink_1", f"versions: {versions}")
    had = len(versions["versions"])
    code, back = run("restore", doc, versions["versions"][0]["saved"])
    check(code == 0 and len(back["graph"]["elements"]) == 2 and
          len(run("versions", doc)[1]["versions"]) == had + 1, f"restored: {back}")
    check(run("restore", doc, "yesterday")[0] == 1, "no such version")
    run("edit", doc, '[{"op":"remove_element","element":"fakesink_1"}]')

    print("-- picture: into a file or on stdout, whatever the values are, without what is private")
    shown = os.path.join(tmp, "shown.conf")
    open(shown, "w").write("[gstpipestudio]\nversion=1\n[element:cam]\nfactory=rtspsrc\nprop.location=rtsp://ana:1234@10.0.0.5/door\n"
                           "[element:out]\nfactory=filesink\nprop.location=</svg><script>&\"\n"
                           "[link:0]\nsrc=cam\nsrcpad=stream_%u#0\nsink=out\nsinkpad=sink\n")
    svg = os.path.join(tmp, "shown.svg")
    code, drawn = run("picture", shown, svg)
    check(code == 0 and drawn["path"] == svg and
          drawn["takenOut"] == ["the user name and password in cam's location"], f"picture: {drawn}")
    picture = open(svg).read()
    texts = [t for e in ET.fromstring(picture).iter() for t in e.itertext()]
    check('</svg><script>&"' in texts and "rtsp://10.0.0.5/door" in texts and "1234" not in picture, f"drawn: {texts}")
    p = subprocess.run([GPS_EDIT, "picture", shown], capture_output=True, text=True, timeout=60,
                       env={**os.environ, "GPS_USER_DIR": user})
    check(p.returncode == 0 and p.stdout == picture + "\n" and "the user name and password" in p.stderr,
          f"on stdout: {p.stdout[:200]!r} {p.stderr!r}")
    check("prefers-color-scheme" in picture, "light and dark")
    run("picture", "--dark", shown, svg)
    check("prefers-color-scheme" not in open(svg).read(), "only dark")
    before = open(shown).read()
    check(run("picture", shown, shown)[0] == 2 and open(shown).read() == before, "never over the pipeline")

    print("-- share: a link with the pipeline in it, without the password")
    code, link = run("share", shown)
    check(code == 0 and link["takenOut"] == ["the user name and password in cam's location"]
          and link["url"].startswith("https://mevlt01001.github.io/GstPipeStudio/view/#p="), f"share: {link}")

    print("-- launch: the command itself on stdout, what it cannot say on stderr")
    open(shown, "a").write("[expose:door]\ntarget=cam.location\n")
    p = subprocess.run([GPS_EDIT, "launch", shown], capture_output=True, text=True, timeout=60,
                       env={**os.environ, "GPS_USER_DIR": user})
    check(p.returncode == 0 and p.stdout == "gst-launch-1.0 \\\n  rtspsrc location=rtsp://ana:1234@10.0.0.5/door ! \\\n"
          "  filesink location='\"</svg><script>&\\\"\"'\n" and "Not in the command: " in p.stderr and "(door)" in p.stderr
          and "Take out before you show it to others: the user name and password in cam's location" in p.stderr,
          f"launch: {p.stdout!r} {p.stderr!r}")
    open(got := os.path.join(tmp, "nothing.conf"), "w").write("[gstpipestudio]\nversion=1\n")
    code, none = run("launch", got)
    check(code == 1 and "is empty" in none["error"], f"nothing to launch: {none}")

    print("-- backups: listed, recovered into a file of their own, discarded")
    backups = os.path.join(user, "state", "backups")
    os.makedirs(backups)
    for bid, path in (("001-0", doc), ("002-0", "")):
        open(os.path.join(backups, bid + ".conf"), "w").write(open(doc).read())
        open(os.path.join(backups, bid + ".path"), "w").write(path)
    code, listed = run("backups")
    check(code == 0 and listed["backups"] == [{"id": "001-0", "path": doc, "inUse": False}, {"id": "002-0", "path": "", "inUse": False}],
          f"backups: {listed}")
    code, refused = run("recover", "001-0", doc)
    check(code == 1 and "already" in refused["error"], f"not over a file: {refused}")
    got = os.path.join(tmp, "got.conf")
    code, recovered = run("recover", "001-0", got)
    check(code == 0 and recovered["path"] == got and len(recovered["graph"]["elements"]) == 1 and os.path.exists(got),
          f"recovered: {recovered}")
    code, left = run("discard", "002-0")
    check(code == 0 and left["backups"] == [], f"discarded: {left}")
    code, none = run("discard", "002-0")
    check(code == 1 and "no backup" in none["error"], f"no such backup: {none}")

    print("-- the template library: list, import, rename, export, remove")
    code, listed = run("templates")
    check(code == 0 and listed["templates"] == [], f"none yet: {listed}")
    code, imported = run("template-import", doc, "rig")
    library = os.path.join(user, "data", "templates")
    check(code == 0 and imported["templates"] == [{"name": "rig", "path": os.path.join(library, "rig.conf")}],
          f"imported: {imported}")
    code, renamed = run("template-rename", "rig", "big rig")
    check(code == 0 and [t["name"] for t in renamed["templates"]] == ["big rig"], f"renamed: {renamed}")
    out = os.path.join(tmp, "rig-out.conf")
    code, _ = run("template-export", "big rig", out)
    check(code == 0 and os.path.exists(out), "exported")
    code, removed = run("template-remove", "big rig")
    check(code == 0 and removed["templates"] == [] and
          os.path.exists(os.path.join(user, "trash", "files", "big_rig.conf")), f"removed: {removed}")
    code, none = run("template-remove", "big rig")
    check(code == 1 and "no template named" in none["error"], f"no such template: {none}")

    print("-- a pipeline of a project: its saves keep versions and tell the project")
    project = os.path.join(tmp, "proj")
    os.makedirs(project)
    open(os.path.join(project, "proj.gpsproj"), "w").write("[project]\nname=proj\nformat=1\n")
    inside = os.path.join(project, "p.conf")
    code, _ = run("new", inside)
    code, _ = run("edit", inside, '[{"op":"add_element","factory":"fakesink"}]')
    check(code == 0 and len(run("versions", inside)[1]["versions"]) == 1, "a version kept")
    check("[conf p.conf]" in open(os.path.join(project, "proj.gpsproj")).read(), "the project knows it")

    print("-- fix: what its links lack is put in, and nothing else")
    lacking = os.path.join(tmp, "lacking.conf")
    run("new", lacking)
    run("edit", lacking, json.dumps([
        {"op": "add_element", "factory": "videotestsrc", "id": "s", "props": {"num-buffers": 5}},
        {"op": "add_after", "element": "s", "factory": "videoscale", "id": "z"},
        {"op": "add_element", "factory": "fakesink", "id": "k"},
        {"op": "set_link_caps", "src": "s", "caps": "video/x-raw,format=I420"},
        {"op": "connect", "src": "z", "sink": "k", "caps": "video/x-raw,format=GRAY8"}]))
    code, fixed = run("fix", lacking)
    check(code == 0 and fixed["made"] == ["Put videoconvert behind videoscale_1"] and fixed["left"] == [], f"fix: {fixed}")
    text = open(lacking).read()
    check(text.count("factory=videoconvert") == 1 and run("fix", lacking)[1]["made"] == [], "once")
    check(open(lacking).read() == text, "a second time changes nothing")

    print("-- fix: caps the source can make and the element behind does not take, and the other way round")
    def linked(factory, caps, sink, *put):
        lacking = os.path.join(tmp, f"{factory}-{sink}-{len(put)}-{len(caps)}.conf")
        run("new", lacking)
        run("edit", lacking, json.dumps([
            {"op": "add_element", "factory": factory, "id": "s", "props": {"num-buffers": 5}},
            *({"op": "add_after", "element": "s", "factory": f, "id": "s"} for f in put),
            {"op": "add_element", "factory": sink, "id": "t"}, {"op": "add_after", "element": "t", "factory": "fakesink"},
            {"op": "connect", "src": "s", "sink": "t", "caps": caps}]))
        code, fixed = run("fix", lacking)
        shown = run("show", lacking)[1]["graph"]["links"]
        return code, fixed, [(l["srcElement"].split("_")[0], l["sinkElement"].split("_")[0], l["caps"]) for l in shown]
    for factory, caps, sink, convert in (("videotestsrc", "video/x-raw,format=I420", "alphacolor", "videoconvert"),
                                         ("videotestsrc", "video/x-raw,format=RGB", "theoraenc", "videoconvert"),
                                         ("audiotestsrc", "audio/x-raw,format=S16LE", "vorbisenc", "audioconvert")):
        code, fixed, links = linked(factory, caps, sink)
        check(code == 0 and fixed["ok"] and len(fixed["made"]) == 1 and fixed["left"] == [], f"{sink}: {fixed}")
        check((factory, convert) in [l[:2] for l in links if l[2]] and (convert, sink, "") in links, f"{sink}: {links}")
    code, fixed, links = linked("videotestsrc", "video/x-raw,format=I420", "theoraenc", "alphacolor")
    check(code == 0 and len(fixed["made"]) == 1 and ("alphacolor", "videoconvert", "") in links, f"before: {fixed} {links}")

    print("-- fix: what does not help goes again, and it ends")
    code, fixed, links = linked("videotestsrc", "video/x-raw,format=NONE", "theoraenc")
    check(code == 1 and not fixed["ok"] and fixed["made"] == [] and "asks for NONE" in fixed["error"], f"in vain: {code} {fixed}")
    check(len(links) == 2, f"as it was: {links}")

    print("-- the examples: each says what it does, and can be opened")
    code, answer = run("examples")
    check(code == 0 and len(answer["examples"]) >= 10, f"examples: {code} {answer}")
    camera = next((e for e in answer["examples"] if e["title"] == "Watch a network camera"), {})
    check(camera.get("words") and [p["name"] for p in camera["parameters"]] == ["address", "latency"], f"a camera: {camera}")
    check(run("show", camera["path"])[0] == 0, "it can be read")
    code, seen = at_terminal(GPS_EDIT, "examples", columns=80)
    check(code == 0 and seen.startswith(f"In {os.path.dirname(camera['path'])}:\n") and
          re.search(r"\nnetwork-camera\.conf +Watch a network camera\n    address: the camera's address\n    latency: ", seen),
          f"to a person in words: {seen}")
    check(all(os.path.basename(e["path"]) in seen and e["title"] in seen for e in answer["examples"]) and
          max(map(len, seen.splitlines()[1:])) <= 80, f"all of them, in the room there is: {seen}")
    code, seen = at_terminal(GPS_EDIT, "examples", "--json")
    check(code == 0 and json.loads(seen) == answer, f"--json in a terminal: {seen}")

    print("-- usage")
    for args, says in (((), "--help"), (("edit", doc), "gps-edit edit <pipeline.conf> <operations"),
                       (("edit", doc, "{not json"), "a JSON list"), (("show",), "gps-edit show <pipeline.conf>"),
                       (("show", doc, doc), "gps-edit show <pipeline.conf>"), (("fly", doc), "no command fly")):
        code, answer = run(*args)
        check(code == 2 and says in answer["error"], f"usage {args}: {code} {answer}")
    code, answer = run("show", os.path.join(tmp, "none.conf"))
    check(code == 1 and "cannot read" in answer["error"], f"no file: {answer}")

print("cli_doc_test:", "FAILED" if failed else "ok")
sys.exit(1 if failed else 0)
