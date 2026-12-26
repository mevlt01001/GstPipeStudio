"""gps-mcp: a custom element made by an AI client with what the guide says, used, and packaged; with the real compiler.
cli_mcp_build_test.py <bin folder>"""
import json
import os
import re
import shutil
import sys
import tempfile
import time

import mcp
from mcp import Mcp, check


def element(m, folder):
    print("-- an element, by the guide's own example")
    ok, guide = m.call("get_studio_manual", topic="element-sdk")
    spec = json.loads(re.search(r"```json\n(.*?)```", guide, re.S).group(1))
    body = re.search(r"```cpp\n(.*?)```", m.call("get_studio_manual", topic="element-code")[1], re.S).group(1)
    made = m.tool("scaffold_custom_plugin", spec=spec)
    check(made["status"] == "ok" and made["source"] == os.path.join(folder, "user/plugins/tint/tint.cpp"), f"made: {made}")
    code = m.tool("get_custom_plugin_code", id="tint")["code"]
    mine = re.sub(r"(// gps:hole work\n).*?(// gps:end work\n)", lambda g: g[1] + body + g[2], code, count=1, flags=re.S)
    check(mine != code and "prop_amount_" in mine, "the guide's code has a place")

    m.tool("update_custom_plugin_code", id="tint", source=mine.replace("uint8_t* row", "nonsense* row"))
    bad = json.loads(m.no("build_custom_plugin", id="tint").removeprefix("build_custom_plugin: "))
    line = mine.split("\n").index(next(l for l in mine.split("\n") if "uint8_t* row" in l)) + 1
    check(bad["status"] == "error" and bad["message"] == "Plugin compilation failed." and
          any(d["line"] == line and "nonsense" in d["message"] for d in bad["diagnostics"]), f"why not: {bad}")
    check("nosuch" in m.no("build_custom_plugin", id="nosuch"), "one that is not there")

    m.tool("update_custom_plugin_code", id="tint", source=mine)
    built = m.tool("build_custom_plugin", id="tint")
    check(built["factories"] == ["tint"] and built["module"] == os.path.join(folder, "user/plugins/.bin/libgsttint.so") and not built["diagnostics"], f"built: {built}")
    check("not tried" in built["message"] and "try_custom_plugin" in built["message"], f"and what comes next: {built['message']}")
    check([(p["id"], p["state"], p["installed"]) for p in m.tool("list_custom_plugins")["plugins"]] == [("tint", "built", "current")], "listed")
    check([p["name"] for p in m.tool("inspect_element", factory="tint")["properties"] if p["name"] == "amount"] == ["amount"], "its property")

    # it works: a black picture becomes a little red
    raw = os.path.join(folder, "a.raw")
    m.edit({"op": "add_gst_launch", "description": "videotestsrc num-buffers=2 pattern=black ! videoconvert ! video/x-raw,format=RGBA,width=16,height=16 ! "
            f"tint name=t amount=77 ! filesink location={raw}"})
    v = m.tool("validate_pipeline")
    check(v["status"] == "ok" and v["complete"], f"validated: {v['status']} {v['message']}")
    check(m.tool("probe_pipeline_metrics", durationMs=20000)["status"] == "eos", "played")
    with open(raw, "rb") as f:
        check(f.read(4) == bytes([77, 0, 0, 255]), "the picture")

    # changing it: a property more
    spec["properties"].append({"name": "blue", "type": "Int", "default": "9", "min": "0", "max": "255"})
    m.tool("scaffold_custom_plugin", spec=spec)
    check(m.tool("list_custom_plugins")["plugins"][0]["state"] == "outdated", "to be built again")
    m.tool("build_custom_plugin", id="tint")
    check("blue" in [p["name"] for p in m.tool("inspect_element", factory="tint")["properties"]], "the new property is known")


def scripted(m, folder):
    print("-- an element written in the element language, by the guide's own script")
    ok, guide = m.call("get_studio_manual", topic="element-sdk")
    spec = json.loads(re.search(r"```json\n(.*?)```", guide, re.S).group(1))
    script = re.search(r"```text\n(.*?)```", m.call("get_studio_manual", topic="element-language")[1], re.S).group(1)
    spec.update(id="redden", longName="Redden")
    check(m.tool("scaffold_custom_plugin", spec=spec)["status"] == "ok", "made")
    written = m.tool("set_custom_plugin_script", id="redden", script=script)
    check(written["status"] == "ok" and not [p for p in written["problems"] if p["severity"] == "error"], f"written: {written}")
    # a mistake in a cpp: block is found by the compiler before a build, on its script line
    wrong = script + "    cpp:\n        nonsense_call();\n"
    m.tool("set_custom_plugin_script", id="redden", script=wrong)
    bad = json.loads(m.no("analyze_custom_plugin", id="redden").removeprefix("analyze_custom_plugin: "))
    check(any(d["part"] == "work" and d["scriptLine"] == 5 and "nonsense_call" in d["message"] for d in bad["diagnostics"]), f"analyzed: {bad}")
    m.tool("set_custom_plugin_script", id="redden", script=script)
    check(m.tool("analyze_custom_plugin", id="redden")["status"] == "ok", "clean")
    # the same work as blocks, sent back: the same script
    blocks = m.tool("get_custom_plugin_blocks", id="redden")
    check(any(e["script"] == "amount" for e in blocks["palette"]), "the palette has the property")
    m.tool("set_custom_plugin_blocks", id="redden", blocks=blocks["blocks"])
    check(m.tool("get_custom_plugin_script", id="redden")["script"] == script, "blocks are the script")
    check(m.tool("build_custom_plugin", id="redden")["factories"] == ["redden"], "built")
    raw = os.path.join(folder, "r.raw")
    m.edit({"op": "clear"}, {"op": "add_gst_launch", "description": "videotestsrc num-buffers=1 pattern=black ! videoconvert ! "
            f"video/x-raw,format=RGBA,width=4,height=4 ! redden amount=99 ! filesink location={raw}"})
    check(m.tool("probe_pipeline_metrics", durationMs=20000)["status"] == "eos", "played")
    with open(raw, "rb") as f:
        check(f.read(4) == bytes([99, 0, 0, 255]), "the picture")
    tried = m.tool("try_custom_plugin", id="redden")
    check(tried["framesOut"] == 40 and len(tried["meanAfter"]) == 3 and tried["summary"], f"tried: {tried}")


def cancelled(m, folder):
    print("-- a build nobody waits for")
    code = m.tool("get_custom_plugin_code", id="tint")["code"]
    # the compiler waits for this file, however fast the computer is
    never = os.path.join(folder, "never.h")
    os.mkfifo(never)
    m.tool("update_custom_plugin_code", id="tint",
           source=code.replace("// gps:hole helpers\n", f'// gps:hole helpers\n#include "{never}"\n'))
    m.last += 1
    m.send("tools/call", {"name": "build_custom_plugin", "arguments": {"id": "tint"}}, m.last)
    time.sleep(1)
    began = time.monotonic()
    m.send("notifications/cancelled", {"requestId": m.last})
    state = next(p for p in m.tool("list_custom_plugins")["plugins"] if p["id"] == "tint")  # the next one is answered, and nothing before it
    check(time.monotonic() - began < 5 and state["state"] == "needs-build", f"stopped: {state}")
    m.tool("update_custom_plugin_code", id="tint", source=code.replace("// gps:hole helpers\n", "// gps:hole helpers\n// again\n"))
    m.tool("build_custom_plugin", id="tint")


def package(m, folder):
    print("-- a library of it")
    out = os.path.join(folder, "out")
    m.edit({"op": "clear"}, {"op": "add_gst_launch", "description": "videotestsrc num-buffers=2 ! videoconvert ! tint ! fakesink"},
           {"op": "expose_param", "name": "amount", "element": "tint_2", "property": "amount"})
    ok, text = m.call("generate_host_integration_prompt", moduleName="red_engine", targetAudience="UI")
    check(ok and "**For:** UI" in text and '// pipe->setParam("amount"' in text, f"the text: {text[:300]}")
    made = m.tool("export_pipeline_so", moduleName="red_engine", outputDir=out, version="1.2")
    check(made["status"] == "ok" and made["library"] == os.path.join(out, "libred_engine.so") and [p["name"] for p in made["params"]] == ["amount"], f"made: {made}")
    check(os.path.isfile(os.path.join(out, "plugins/libgsttint.so")), "the element goes with it")
    with open(made["guide"]) as f:
        guide = f.read()
    check("1.2" in guide and "red_engine" in guide, "its guide")


def main():
    bin, folder = sys.argv[1], tempfile.mkdtemp(prefix="gps-mcp-build-")
    try:
        m = Mcp(bin, folder)
        m.ask("initialize", {"protocolVersion": "2025-06-18", "clientInfo": {"name": "test", "version": "1"}, "capabilities": {}})
        element(m, folder)
        scripted(m, folder)
        cancelled(m, folder)
        package(m, folder)
        code, rest, err = m.end()
        check(code == 0 and not rest, f"a clean end: {code} {rest} {err[-500:]}")
    finally:
        shutil.rmtree(folder)
    sys.exit(mcp.finish("cli_mcp_build_test"))


if __name__ == "__main__":
    main()
