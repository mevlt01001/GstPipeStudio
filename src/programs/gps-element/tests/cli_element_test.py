"""gps-element with the real tools: making, changing and listing custom elements; then
each kind of them compiled, installed and run with gps-run, and what is imported. argv: bin/, the test plugins' folder."""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time

USAGE = ("gps-element [--plugins <folder>] new <id> --kind <kind> | new <definition.json> | update <id> <definition.json> | list"
         " | build <id> | install <id> | import <folder or .so> | remove <id>"
         " | parts <id> | check <id> | set-hole <id> <hole> <file> | restore <id>"
         " | script <id> | set-script <id> <file> | analyze <id>"
         " | blocks <id> | set-blocks <id> <file> | way <id>"
         " | try <id> [<folder>]")
KEYS = ["status", "message", "id", "folder", "source", "module", "factories", "diagnostics"]
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def definition(id, **more):
    return {"id": id, "longName": "Element " + id, "ports": [{"name": "sink"}, {"name": "src", "direction": "Src"}], **more}


def conf(*chains):
    """A .conf of chains: each a list of "name=factory key=value ..." or "name.pad" for a pad of one that is there."""
    out, links = ["[gstpipestudio]", "version=1"], []
    for chain in chains:
        ends = []
        for word in chain:
            name, *props = word.split()
            if "=" in name:
                name, factory = name.split("=")
                out += ["", f"[element:{name}]", f"factory={factory}", *("prop." + p for p in props)]
            ends.append(name.split(".") if "." in name else [name, None])
        links += list(zip(ends, ends[1:]))
    for i, ((a, apad), (b, bpad)) in enumerate(links):
        out += ["", f"[link:{i}]", f"src={a}", f"srcpad={apad or 'src'}", f"sink={b}", f"sinkpad={bpad or 'sink'}"]
    return "\n".join(out) + "\n"


def building(tmp, env):
    bin, modules = sys.argv[1], sys.argv[2]
    root = os.path.join(tmp, "built")
    home = os.path.join(root, ".bin")
    running = {**env, "GST_PLUGIN_PATH_1_0": home, "GST_REGISTRY_1_0": os.path.join(tmp, "run.bin")}
    started = lambda *args: [os.path.join(bin, "gps-element"), "--plugins", root, *args]

    def tool(*args, **more):
        p = subprocess.run(started(*args), capture_output=True, text=True, errors="replace", timeout=120, env={**env, **more}, cwd=tmp)
        lines = p.stdout.splitlines()
        check(len(lines) == 1, f"{args}: one line, got {lines}")
        d = json.loads(lines[-1]) if lines else {}
        return p.returncode, d, p.stderr

    def refused(why, *args, **more):
        code, d, _ = tool(*args, **more)
        check(code == 1 and list(d) == KEYS and d["status"] == "error" and why in d["message"], f"{args}: {code} {d}")
        return d

    def state(id):
        return next((f'{r["state"]} {r["installed"]}' for r in tool("list")[1]["plugins"] if r["id"] == id), None)

    def write(path, value):
        path = os.path.join(tmp, path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(value)
        return path

    def give(command, *words, **more):
        return tool(command, *words, write("given.json", json.dumps(more)))

    def build(id):
        code, d, log = tool("build", id)
        module = os.path.join(root, id, "build", f"libgst{id}.so")
        check((code, d) == (0, dict(zip(KEYS, ["ok", "", id, "", "", module, [], []]))), f"build {id}: {code} {d} {log[-2000:]}")
        return log

    def install(id):
        code, d, _ = tool("install", id)
        want = dict(zip(KEYS, ["ok", "", id, "", "", os.path.join(home, f"libgst{id}.so"), [id], []]))
        check((code, d) == (0, want), f"install {id}: {code} {d}")

    def runs(text, what):
        p = subprocess.run([os.path.join(bin, "gps-run"), write("run.conf", text), "--timeout-ms", "20000"],
                           capture_output=True, text=True, errors="replace", timeout=60, env=running)
        check(p.returncode == 0, f"{what} runs: {p.returncode} {p.stdout} {p.stderr[-1500:]}")

    def props(id):
        p = subprocess.run([os.path.join(bin, "gps-inspect"), "element", id], capture_output=True, text=True, timeout=60, env=running)
        check(p.returncode == 0, f"gps-inspect element {id}: {p.stdout[:300]}")
        return [x["name"] for x in json.loads(p.stdout).get("properties", [])]

    # the kinds of element as the generator writes them: made, compiled without a warning, installed, run
    sink, src = {"name": "sink"}, {"name": "src", "direction": "Src"}
    audio = {"capsPreset": "AudioRaw", "capsDetail": "S16LE"}
    queue = {"inputMode": "BoundedQueue"}
    alpha = {"name": "alpha", "capsPreset": "CustomMime", "capsDetail": "application/x-float", "inputMode": "Mailbox", "mailboxDefault": "0.5"}
    video, end = "v=videotestsrc num-buffers=5", "k=fakesink sync=false"
    kinds = {
        "VideoFilter": ([sink, src], {}, lambda e: conf([video, e, end])),
        "AudioFilter": ([{**sink, **audio}, {**src, **audio}], {}, lambda e: conf(["a=audiotestsrc num-buffers=5", e, end])),
        "Transform": ([sink, src], {}, lambda e: conf([video, e, end])),
        "Source": ([src], {"uriProtocol": "gps-demo"}, lambda e: conf([e, end])),
        "Sink": ([sink], {}, lambda e: conf([video, e])),
        "GeneralElement": ([{**sink, **queue}, src, alpha], {}, lambda e: conf([video, e, end])),
        "Auto": ([{**sink, **queue}, src, {**sink, **queue, "name": "aux"}], {"coordination": "PtsWindow"},
                 lambda e: conf([video, e, end], ["w=videotestsrc num-buffers=5", "e.aux"])),
    }
    for kind, (ports, more, pipeline) in kinds.items():
        id = "gps_" + kind.lower()
        code, d, _ = give("new", id=id, longName=kind, archetype=kind, ports=ports, **more)
        check(code == 0, f"new {kind}: {d}")
        log = build(id)
        check("$ " in log and log.splitlines()[-1] == "Verified GStreamer factory " + id, f"the compiler is heard: {log[-300:]}")
        check(state(id) == "built no", f"{kind}: {state(id)}")
        install(id)
        check(state(id) == "built current", f"{kind}: {state(id)}")
        runs(pipeline("e=" + id), kind)
        # try: played on a test picture, if it has one, and what it did to it
        code, d, _ = tool("try", id, root)
        if kind in ("VideoFilter", "Transform", "Source"):
            names = ("after",) if kind == "Source" else ("before", "after")
            check(code == 0 and d["framesOut"] == (3 if kind == "Source" else 40) and d["summary"] and d["files"] == [os.path.join(root, f"{id}-{n}.ppm") for n in names] and
                  all(map(os.path.isfile, d["files"])), f"try {kind}: {code} {d}")
        else:
            check(code == 1 and "video picture" in d["message"], f"try {kind}: {code} {d}")

    # an update that adds a property: the author's code stays, the property is there after a build and an install
    id = "gps_videofilter"
    source = os.path.join(root, id, id + ".cpp")
    write(source, open(source).read().replace("(void)frame;", "/* mine */ (void)frame;"))
    give("update", id, id=id, longName="x", archetype="VideoFilter", ports=[sink, src], properties=[{"name": "gain", "type": "Int", "default": "25"}])
    check(state(id) == "outdated current", f"after an update: {state(id)}")
    refused(f"Build {id} before installing it.", "install", id)
    check("gain" not in props(id), "what is installed is the old one")
    build(id)
    check(state(id) == "built old", f"built again: {state(id)}")
    install(id)
    check("gain" in props(id) and "/* mine */" in open(source).read(), f"the property is there: {props(id)}")
    runs(conf([video, f"e={id} gain=7", end]), "with the property")

    # a source that does not compile: its place is told, and the installed module goes on working
    good = open(source).read()
    write(source, good + "#error on purpose\n")
    d = refused("Plugin compilation failed.", "build", id)
    lines = good.count("\n") + 1
    check(any(x["file"] == source and x["line"] == lines and "on purpose" in x["message"] and "error" in x["severity"] for x in d["diagnostics"]), f"diagnostics: {d}")
    check(d["id"] == id and not d["module"] and state(id) == "failed old", f"not built: {d} {state(id)}")
    refused("Build ", "install", id)
    runs(conf([video, f"e={id} gain=7", end]), "the installed module")
    # one that compiles and registers nothing of that name
    other = good.replace(f'(plugin, "{id}"', '(plugin, "something_else"')
    check(other != good, "the line that registers it")
    write(source, other)
    refused(f"The module did not register the expected factory {id}.", "build", id)
    write(source, good)
    refused("GpsElementSdkConfig.cmake was not found.", "build", id, GPS_ELEMENT_SDK_DIR="/nonexistent")

    # SIGINT ends the compiler too; nothing is verified then
    write(source, good + "\n#include <regex>\nstatic std::regex slow(\"a\");\n")
    p = subprocess.Popen(started("build", id), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env, cwd=tmp)
    for line in p.stderr:
        if line.startswith("$ ") and "--build" in line:
            break
    time.sleep(0.5)
    p.send_signal(signal.SIGINT)
    out, _ = p.communicate(timeout=20)
    check(p.returncode == 1 and json.loads(out)["message"] == "The build was stopped.", f"SIGINT: {p.returncode} {out}")
    check(state(id) == "needs-build old", f"after SIGINT: {state(id)}")
    left = [pid for pid in os.listdir("/proc") if pid.isdigit() and str(root).encode() in cmdline(pid)]
    check(not left, f"nothing goes on compiling: {left}")
    write(source, good)

    # a folder of sources from elsewhere
    from_ = os.path.join(tmp, "from", "gps_far")
    subprocess.run([os.path.join(bin, "gps-element"), "--plugins", os.path.join(tmp, "from"), "new",
                    write("far.json", json.dumps({"id": "gps_far", "longName": "Far", "ports": [sink, src]}))], capture_output=True, env=env)
    code, d, _ = tool("import", "from/gps_far")
    folder = os.path.join(root, "gps_far")
    check((code, d) == (0, dict(zip(KEYS, ["ok", "", "gps_far", folder, os.path.join(folder, "gps_far.cpp"), "", [], []]))), f"import: {code} {d}")
    refused("The factory ID gps_far is already in use.", "import", from_)
    build("gps_far")
    install("gps_far")
    runs(conf([video, "e=gps_far", end]), "an imported source")

    # a module with two factories
    two = shutil.copy(os.path.join(modules, "libgpstesttwo.so"), os.path.join(tmp, "libgstgpstesttwo.so"))
    refused("named libgst<name>.so", "import", os.path.join(modules, "libgpstesttwo.so"))
    both = ["gpstesttwo", "gpstesttwo_more"]
    code, d, _ = tool("import", two)
    check((code, {**d, "factories": sorted(d.get("factories", []))}) ==
          (0, dict(zip(KEYS, ["ok", "", "", "", "", os.path.join(home, "libgstgpstesttwo.so"), both, []]))), f"import of a module: {code} {d}")
    check([state(x) for x in both] == ["built current"] * 2, "both are there")
    runs(conf([video, "a=gpstesttwo", "b=gpstesttwo_more", end]), "both of them")
    refused("A module named libgstgpstesttwo.so already exists.", "import", two)
    refused("This plugin has no buildable source.", "build", "gpstesttwo")
    refused("", "import", shutil.copy(os.path.join(modules, "libgpstestcrash.so"), os.path.join(tmp, "libgstgpstestcrash.so")))
    refused("There is no plugin none.", "build", "none")
    refused("There is no plugin none.", "install", "none")

    # removed: the sources to the trash; a module another element comes from stays
    user = {"GPS_USER_DIR": os.path.join(tmp, "user")}
    code, d, _ = tool("remove", "gpstesttwo", **user)
    check(code == 0 and "gpstesttwo" not in [r["id"] for r in d["plugins"]], f"remove: {code} {d}")
    check(state("gpstesttwo_more") == "built current", "the other factory of its module stays")
    code, d, _ = tool("remove", "gps_far", **user)
    check(code == 0 and state("gps_far") is None and not os.path.exists(os.path.join(home, "libgstgps_far.so")), f"remove: {d}")
    check(os.path.exists(os.path.join(tmp, "user", "trash", "files", "gps_far", "gps_far.cpp")), "in the trash")
    refused("there is no custom element gps_far", "remove", "gps_far", **user)


def cmdline(pid):
    try:
        with open(f"/proc/{pid}/cmdline", "rb") as f:
            return f.read()
    except OSError:
        return b""


def main():
    program = os.path.join(sys.argv[1], "gps-element")
    tmp = tempfile.mkdtemp(prefix="gps-element-")
    root = os.path.join(tmp, "plugins")
    env = {**os.environ, "GST_REGISTRY_1_0": os.path.join(tmp, "registry.bin"), "GPS_USER_DIR": tmp}

    def run(*args, program=program):
        p = subprocess.run([program, *args], capture_output=True, text=True, errors="replace", timeout=60, env=env, cwd=tmp)
        lines = [json.loads(l) for l in p.stdout.split("\n") if l]
        check(len(lines) == 1, f"{args}: one line, got {lines}")
        return p.returncode, lines[0] if lines else {}

    def tool(*args):
        return run("--plugins", root, *args)

    def written(name, value):
        path = os.path.join(tmp, name)
        with open(path, "w") as f:
            f.write(value if isinstance(value, str) else json.dumps(value))
        return path

    def refused(why, *args):
        code, d = tool(*args)
        check(code == 1 and list(d) == KEYS and d["status"] == "error" and why in d["message"] and not d["id"], f"{args}: {code} {d}")

    try:
        check(tool("list") == (0, {"plugins": []}), "nothing yet")
        check(not os.path.exists(root), "looking makes nothing")

        # new
        one = written("one.json", definition("my_el"))
        code, d = tool("new", one)
        folder, source = os.path.join(root, "my_el"), os.path.join(root, "my_el", "my_el.cpp")
        check((code, d) == (0, dict(zip(KEYS, ["ok", "", "my_el", folder, source, "", [], []]))), f"new: {code} {d}")
        check(sorted(os.listdir(root)) == ["my_el"] and sorted(os.listdir(folder)) == ["CMakeLists.txt", "my_el.cpp", "plugin.json"], "its files")
        manifest = json.load(open(os.path.join(folder, "plugin.json")))
        check(manifest["schema"] == 1 and manifest["id"] == "my_el" and manifest["license"] == "LGPL", f"plugin.json: {manifest}")
        check(tool("new", os.path.join(folder, "plugin.json"))[0] == 1, "its own plugin.json is a definition, but the name is taken")

        refused("The factory ID my_el is already in use.", "new", one)
        refused("The factory ID tee is already in use.", "new", written("tee.json", definition("tee")))  # GStreamer's own
        refused("not valid JSON", "new", written("broken.json", "{"))
        refused("unknown key in the element definition: what", "new", written("unknown.json", definition("x", what=1)))
        refused("cannot read /nonexistent.json", "new", "/nonexistent.json")
        check(os.listdir(root) == ["my_el"], f"nothing is left behind: {os.listdir(root)}")

        # new, by its kind alone: with work that compiles, and a definition to go on from
        for kind, language in (("video-filter", "script"), ("sink", "script"), ("general-element", "cpp")):
            id = "by_" + kind.replace("-", "_")
            code, d = tool("new", id, "--kind", kind)
            check(code == 0 and d["id"] == id, f"new --kind {kind}: {code} {d}")
            code, d = tool("script", id)
            check(d["language"] == language and not d["problems"], f"its script: {d}")
            shutil.rmtree(os.path.join(root, id))
        code, d = tool("new", "x", "--kind", "filter")
        check(code == 2 and "video-filter" in d["error"], f"a kind there is none of: {code} {d}")
        refused("factory ID", "new", "My red", "--kind", "video-filter")
        refused("--kind", "new", "my_red")

        # update: the author's code stays, the definition's part is new
        with open(source) as f:
            mine = f.read().replace("(void)frame;", "/* mine */ (void)frame;")
        written(source, mine)
        two = definition("my_el", properties=[{"name": "level", "type": "Int", "default": "3"}])
        code, d = tool("update", "my_el", written("two.json", two))
        text = open(source).read()
        check(code == 0 and d["id"] == "my_el" and "/* mine */" in text and "prop_level_" in text, f"update: {code} {d}")
        check(json.load(open(os.path.join(folder, "plugin.json")))["properties"][0]["default"] == "3", "plugin.json is new")

        fixed = "The factory ID and resolved C++ base class are fixed after creation."
        refused(fixed, "update", "my_el", written("other.json", definition("other")))
        refused(fixed, "update", "my_el", written("kind.json", {**two, "ports": two["ports"][:1]}))
        refused("There is no plugin none.", "update", "none", one)
        refused("There is no plugin ../plugins/my_el.", "update", "../plugins/my_el", one)
        # parts: the frozen ones the studio's, the holes the author's
        code, d = tool("parts", "my_el")
        names = [(p["name"], p["kind"]) for p in d["parts"]]
        check(code == 0 and d["kind"] == "VideoFilter" and ("work", "hole") in names and ("machinery", "frozen") in names
              and all(p["what"] for p in d["parts"]) and d["changed"] == [], f"parts: {code} {names}")
        check(tool("check", "my_el")[0] == 0, "check: nothing changed by hand")
        refused("the part head is frozen: the studio writes it from the definition", "set-hole", "my_el", "head", written("h.txt", "x"))
        code, d = tool("set-hole", "my_el", "helpers", written("helpers.txt", "    int mine_ = 1;"))
        check(code == 0 and "    int mine_ = 1;\n// gps:end helpers" in open(source).read(), f"set-hole: {code} {d}")
        written(source, open(source).read().replace("return isInPlace();", "return false;"))
        code, d = tool("check", "my_el")
        check(code == 1 and d["changed"] == ["machinery"], f"check: a frozen part changed by hand: {code} {d}")
        check(tool("restore", "my_el")[0] == 0 and tool("check", "my_el")[0] == 0 and "int mine_ = 1;" in open(source).read(), "restore: the frozen back, the holes kept")
        text = open(source).read()
        written(source, text.replace("// gps:end work\n", ""))
        refused("part work has no end before the next part", "update", "my_el", one)
        check(json.load(open(os.path.join(folder, "plugin.json")))["properties"], "a refused update changes nothing")
        broken = open(source).read()
        check(tool("restore", "my_el")[0] == 0 and open(source).read() == text and open(source + ".broken").read() == broken,
              "restore: a lost marker line put back, the file as it was kept")
        os.remove(source + ".broken")
        code, d = tool("set-hole", "my_el", "helpers", written("marker.txt", "int a;\n// gps:end helpers\nint b;\n"))
        check(code == 1 and "`// gps:end helpers` cannot be written in helpers" in d["message"] and open(source).read() == text,
              f"set-hole: no marker lines: {code} {d}")
        code, d = tool("set-script", "my_el", written("marker.gps", "on frame(f):\n    # gps:end work\n    pass\n"))
        check(code == 1 and "cannot be written in work" in d["message"] and open(source).read() == text, f"set-script: nor there: {code} {d}")
        written(source, text)

        # the language: the work hole written from a script
        code, d = tool("script", "my_el")
        check((code, d["language"], d["script"], d["hole"]) == (0, "cpp", "", "work"), f"script: written in C++: {d}")
        bad = "on frame(f):\n    levl = 1\n    level = 2\n"
        code, d = tool("set-script", "my_el", written("bad.gps", bad))
        check(code == 1 and d["status"] == "error" and d["problems"][0]["message"].startswith("`level` is a property")
              and open(source).read() == text, f"set-script: an error writes nothing: {code} {d}")
        good = "on frame(f):\n    for p in f.pixels():\n        p.r = clamp(p.r + level, 0, 255)\n"
        code, d = tool("set-script", "my_el", written("good.gps", good))
        now = open(source).read()
        check(code == 0 and [(p["severity"], p["line"]) for p in d["problems"]] == [("warning", 2)]  # any format
              and "        //| on frame(f):\n" in now and "#include <algorithm>\n// gps:end includes" in now,
              f"set-script: {code} {d}")
        check(tool("script", "my_el")[1]["script"] == good and tool("check", "my_el")[0] == 0, "the script comes back; check is clean")
        written(source, now.replace("gps_sat(std::clamp", "gps_sat(1 + std::clamp"))
        code, d = tool("check", "my_el")
        check(code == 1 and d["changed"] == ["work"], f"check: the C++ under the script changed by hand: {code} {d}")
        written(source, now)
        refused("The script in the work hole does not fit this definition: line 3: there is no name `level`.",
                "update", "my_el", written("nolevel.json", {**two, "properties": []}))
        check(open(source).read() == now, "a refused update changes nothing")

        # analyze: the compiler checks without building; a mistake in a cpp: block is placed on its script line
        broken = good + "        cpp:\n            nonsense_call();\n"
        check(tool("set-script", "my_el", written("broken.gps", broken))[0] == 0, "the language does not read cpp: blocks")
        code, d = tool("analyze", "my_el")
        check(code == 1 and d["status"] == "error" and
              any(x["part"] == "work" and x["scriptLine"] == 5 and "nonsense_call" in x["message"] for x in d["diagnostics"]),
              f"analyze: {code} {d}")
        check(tool("set-script", "my_el", written("good.gps", good))[0] == 0 and tool("analyze", "my_el")[0] == 0, "analyze: clean")

        code, d = tool("way", "my_el")
        check(code == 0 and d["steps"][0]["title"] == "Comes in at sink" and any(s["line"] and s["depth"] for s in d["steps"]) and
              d["steps"][-1]["title"] == "Goes out at src", f"the way: {code} {d}")
        check(tool("way", "nosuch")[0] == 1, "no way through one that is not there")

        # try: played on a test picture, and what it did to it
        code, d = tool("try", "my_el")
        check(code == 1 and "Build and install my_el first" in d["message"], f"try: not installed: {code} {d}")
        check(tool("try", "nosuch")[0] == 1, "one that is not there")

        # blocks: the same work, a change made with blocks is a change of the script
        code, d = tool("blocks", "my_el")
        hook = d["blocks"]["hooks"][0] if code == 0 and d["blocks"] else {}
        check(code == 0 and d["language"] == "script" and hook.get("block") == "hook" and hook["body"][0]["block"] == "for"
              and any(e["script"] == "level" and e["family"] == "Properties" for e in d["palette"]), f"blocks: {code} {d}")
        hook["body"].append({"block": "note", "text": "from blocks"})
        code, d = tool("set-blocks", "my_el", written("b.json", json.dumps(d["blocks"])))
        check(code == 0 and d["status"] == "ok" and d["blocks"]["hooks"][0]["body"][-1]["text"] == "from blocks", f"set-blocks: {code} {d}")
        check(tool("script", "my_el")[1]["script"] == good + "    # from blocks\n", "the script the blocks are")
        code, d = tool("set-blocks", "my_el", written("bad.json", '{"hooks":[{"block":"hook","name":"frame","param":"f","body":[{"block":"fly"}]}]}'))
        check(code == 1 and d["message"] == 'The blocks are not a script: "fly" is not a block that stands in a body', f"bad blocks: {code} {d}")
        check(tool("script", "my_el")[1]["script"] == good + "    # from blocks\n", "refused blocks change nothing")

        # list, also when the folder is relative; a module without its source is listed and not changed
        os.mkdir(os.path.join(root, "bin_el"))
        written(os.path.join(root, "bin_el", "plugin.json"), {**definition("bin_el"), "binaryOnly": True, "module": "libgstbin_el.so"})
        unbuilt = {"state": "needs-build", "installed": "no", "error": ""}
        rows = [{"id": "bin_el", "longName": "Element bin_el", "binaryOnly": True, "folder": os.path.join(root, "bin_el"), "source": "", **unbuilt},
                {"id": "my_el", "longName": "Element my_el", "binaryOnly": False, "folder": folder, "source": source, **unbuilt}]
        check(tool("list") == (0, {"plugins": rows}), f"list: {tool('list')}")
        check(run("--plugins", "plugins/../plugins/", "list") == (0, {"plugins": rows}), "a relative folder")
        check(run("list") == (0, {"plugins": rows}), "the user's own folder")
        refused("This plugin has no editable specification.", "update", "bin_el", written("bin.json", definition("bin_el")))

        # usage
        for args in ([], ["list", "extra"], ["--plugins", root], ["--plugins", root, "what"], ["--plugins", root, "new"], ["--plugins", root, "update", "my_el"], ["list", "--kind", "sink"], ["new", "--kind", "sink"],
                     ["--plugins", root, "list", "extra"], ["--plugins", root, "build"], ["--plugins", root, "install"], ["--plugins", root, "import", "a", "b"], ["--plugins", root, "--what", "list"], ["list", "--plugins"], ["--plugins", "", "list"]):
            check(run(*args) == (2, {"error": USAGE}), f"usage: {args}")

        # started through a link it still finds the worker; without the worker no name can be judged
        link = os.path.join(tmp, "link")
        os.symlink(program, link)
        code, d = run("--plugins", root, "new", written("linked.json", definition("linked")), program=link)
        check(code == 0, f"through a link: {code} {d}")
        alone = shutil.copy(program, os.path.join(tmp, "alone"))
        code, d = run("--plugins", root, "new", written("alone.json", definition("alone")), program=alone)
        check(code == 1 and d["message"] == "GStreamer's elements could not be listed.", f"no worker: {code} {d}")

        building(tmp, env)
    finally:
        shutil.rmtree(tmp)
    print("cli_element_test:", "FAILED" if failures else "ok")
    sys.exit(1 if failures else 0)


main()
