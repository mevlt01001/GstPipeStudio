"""gps-element: making, changing and listing custom elements (docs/v3/step4-element-workshop.md §5); building and installing
them come with step 4c."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

USAGE = "gps-element --plugins <folder> new <definition.json> | update <id> <definition.json> | list"
KEYS = ["status", "message", "id", "folder", "source"]
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def definition(id, **more):
    return {"id": id, "longName": "Element " + id, "ports": [{"name": "sink"}, {"name": "src", "direction": "Src"}], **more}


def main():
    program = os.path.join(sys.argv[1], "gps-element")
    tmp = tempfile.mkdtemp(prefix="gps-v3-element-")
    root = os.path.join(tmp, "plugins")
    env = {**os.environ, "GST_REGISTRY_1_0": os.path.join(tmp, "registry.bin")}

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
        check((code, d) == (0, dict(zip(KEYS, ["ok", "", "my_el", folder, source]))), f"new: {code} {d}")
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
        written(source, text.replace("// END GPS_PLUGIN_SPEC", ""))
        refused("Restore the GPS_PLUGIN_SPEC markers", "update", "my_el", one)
        check(json.load(open(os.path.join(folder, "plugin.json")))["properties"], "a refused update changes nothing")

        # list, also when the folder is relative; a module without its source is listed and not changed
        os.mkdir(os.path.join(root, "bin_el"))
        written(os.path.join(root, "bin_el", "plugin.json"), {**definition("bin_el"), "binaryOnly": True, "module": "libgstbin_el.so"})
        rows = [{"id": "bin_el", "longName": "Element bin_el", "binaryOnly": True, "folder": os.path.join(root, "bin_el"), "source": ""},
                {"id": "my_el", "longName": "Element my_el", "binaryOnly": False, "folder": folder, "source": source}]
        check(tool("list") == (0, {"plugins": rows}), f"list: {tool('list')}")
        check(run("--plugins", "plugins/../plugins/", "list") == (0, {"plugins": rows}), "a relative folder")
        refused("This plugin has no editable specification.", "update", "bin_el", written("bin.json", definition("bin_el")))

        # usage
        for args in ([], ["list"], ["--plugins", root], ["--plugins", root, "what"], ["--plugins", root, "new"], ["--plugins", root, "update", "my_el"],
                     ["--plugins", root, "list", "extra"], ["--plugins", root, "--what", "list"], ["list", "--plugins"]):
            check(run(*args) == (2, {"error": USAGE}), f"usage: {args}")

        # started through a link it still finds the worker; without the worker no name can be judged
        link = os.path.join(tmp, "link")
        os.symlink(program, link)
        code, d = run("--plugins", root, "new", written("linked.json", definition("linked")), program=link)
        check(code == 0, f"through a link: {code} {d}")
        alone = shutil.copy(program, os.path.join(tmp, "alone"))
        code, d = run("--plugins", root, "new", written("alone.json", definition("alone")), program=alone)
        check(code == 1 and d["message"] == "GStreamer's elements could not be listed.", f"no worker: {code} {d}")
    finally:
        shutil.rmtree(tmp)
    print("cli_element_test:", "FAILED" if failures else "ok")
    sys.exit(1 if failures else 0)


main()
