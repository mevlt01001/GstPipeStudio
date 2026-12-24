"""gps-mcp: pipelines built by an AI client, on the machine's own GStreamer elements.   cli_mcp_pipeline_test.py <bin folder>"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import mcp
from mcp import Mcp, check


def two_branches(m):
    print("-- a tee with two branches, then with one")
    made = m.edit({"op": "add_element", "id": "src", "factory": "videotestsrc", "props": {"num-buffers": 10}},
                  {"op": "add_element", "id": "t", "factory": "tee"},
                  *({"op": "add_element", "id": f"{name}{i}", "factory": factory} for i in (1, 2) for name, factory in (("q", "queue"), ("s", "fakesink"))),
                  {"op": "connect", "src": "src", "sink": "t"},
                  *({"op": "connect", "src": a, "sink": b, **pad} for i in (1, 2)
                    for a, b, pad in (("t", f"q{i}", {"srcPad": "src_%u"} if i == 1 else {}), (f"q{i}", f"s{i}", {}))))
    check(made["created"] == ["videotestsrc_0", "tee_1", "queue_2", "fakesink_3", "queue_4", "fakesink_5"], f"names: {made['created']}")
    check([l["srcPad"] for l in made["graph"]["links"] if l["srcElement"] == "tee_1"] == ["src_%u#0", "src_%u#1"], "the tee's pads")
    v = m.tool("validate_pipeline")
    check(v["status"] == "ok" and v["complete"] and v["left"] == [], f"both branches: {v['status']} {v['message']} {v['diagnostics']}")
    state = m.tool("get_pipeline_state")
    check(state["validation"] == v and state["modified"] and state["graph"]["elements"] == made["graph"]["elements"], "the state shows it")

    m.edit({"op": "remove_element", "element": "queue_2", "autoHeal": False}, {"op": "remove_element", "element": "fakesink_3"})
    check(m.tool("get_pipeline_state")["validation"] is None, "a change: the old validation is gone")
    check(m.tool("validate_pipeline")["complete"], "the other branch on its own")


def refusals(m):
    print("-- what is easily taken without a word")
    before = m.tool("get_pipeline_state")
    for why, op in (("nosuchfactory", {"op": "add_element", "factory": "nosuchfactory"}),
                    ("no property speed", {"op": "set_property", "element": "videotestsrc_0", "property": "speed", "value": 1}),
                    ("no src pad out", {"op": "connect", "src": "videotestsrc_0", "srcPad": "out", "sink": "fakesink_5"}),
                    ("no element named x", {"op": "expose_param", "name": "p", "element": "x", "property": "pattern"}),
                    ("unknown field \"srcpad\"", {"op": "disconnect", "src": "tee_1", "srcpad": "src"}),
                    ("value is missing", {"op": "set_property", "element": "videotestsrc_0", "property": "num-buffers"}),
                    ("add_gst_launch", {"op": "add_gst_launch", "description": "videotestsrc ! nosuchfactory"})):
        said = m.no("edit_pipeline", operations=[{"op": "add_element", "factory": "identity"}, op])
        check("op[1] " + op["op"] in said and why in said, f"{op}: {said}")
    check(m.tool("get_pipeline_state") == before, "nothing of them is left")


def launch(m, bin, folder):
    print("-- a gst-launch line in a batch; saved, run, opened")
    made = m.edit({"op": "clear"}, {"op": "add_gst_launch", "description": "videotestsrc num-buffers=5 ! video/x-raw,width=64,height=48 ! videoconvert ! fakesink"},
                  {"op": "set_property", "element": "videotestsrc_0", "property": "num-buffers", "value": 3},
                  {"op": "expose_param", "name": "pattern", "element": "videotestsrc_0", "property": "pattern"})
    check(made["created"] == ["videotestsrc_0", "videoconvert_1", "fakesink_2"], f"names: {made['created']}")
    first = made["graph"]["links"][0]
    check("width=(int)64" in first["caps"] or "width=64" in first["caps"], f"its caps: {first}")
    check(made["graph"]["elements"][0]["props"]["num-buffers"] == "3", "a later operation found it")

    file = os.path.join(folder, "a.conf")
    check("name the file" in m.no("save_pipeline") and "full path" in m.no("save_pipeline", path="a.conf"), "where to?")
    check(m.tool("save_pipeline", path=file) == {"path": file} and not m.tool("get_pipeline_state")["modified"], "saved")
    p = subprocess.run([os.path.join(bin, "gps-run"), file, "pattern=ball", "--timeout-ms", "20000"], capture_output=True, text=True, timeout=30)
    check(p.returncode == 0, f"gps-run: {p.stdout} {p.stderr}")
    m.edit({"op": "set_property", "element": "videotestsrc_0", "property": "num-buffers", "value": None})
    check("not saved" in m.no("open_pipeline", path=file), "open would lose a change")
    m.tool("save_pipeline", path=file + "2.conf")
    opened = m.tool("open_pipeline", path=file)
    check(opened["path"] == file and opened["graph"]["elements"] == made["graph"]["elements"], "opened as it was saved")


def measuring(m):
    print("-- measuring; a cancelled one ends at once and is not answered")
    probe = m.tool("probe_pipeline_metrics", durationMs=800)
    check(probe["status"] == "eos", f"it came to its end: {probe['status']} {probe['message']}")
    check([e["outputBuffers"] for e in probe["elements"]][0] == 3, f"all its buffers are counted: {probe['elements'][0]}")
    m.edit({"op": "set_property", "element": "videotestsrc_0", "properties": {"num-buffers": None, "is-live": True}})
    probe = m.tool("probe_pipeline_metrics", durationMs=1200)
    check(probe["status"] == "interrupted" and [e["element"] for e in probe["elements"]][:1] == ["videotestsrc_0"], f"{str(probe)[:200]}")
    check(any(e["outputBuffers"] for e in probe["elements"]), "buffers went through")

    began = time.time()
    m.send("tools/call", {"name": "probe_pipeline_metrics", "arguments": {"durationMs": 15000}}, "long")
    m.send("tools/call", {"name": "get_pipeline_state", "arguments": {}}, "dropped")
    time.sleep(0.7)
    m.send("ping", id="ping")
    check(m.hear() == {"jsonrpc": "2.0", "id": "ping", "result": {}} and time.time() - began < 5, "ping in the middle of it")
    m.send("notifications/cancelled", {"requestId": "dropped"})
    m.send("notifications/cancelled", {"requestId": "long"})
    check(m.tool("get_pipeline_state")["graph"]["elements"][0]["name"] == "videotestsrc_0" and time.time() - began < 8, "cancelled")


def slow(m):
    print("-- too slow: the answer says why, and its edit helps")
    m.edit({"op": "clear"}, {"op": "add_gst_launch", "description": "videotestsrc is-live=true ! identity name=one sleep-time=22000 ! "
                             "identity name=two sleep-time=22000 ! fakesink sync=false"})
    why = m.tool("probe_pipeline_metrics")["explanation"]
    check(why and why["kind"] == "trouble" and why["what"].startswith("identity_1 and identity_2 cannot keep up"), f"why: {why}")
    check(why and why["edit"] == {"op": "add_after", "factory": "queue", "element": "identity_1", "srcPad": "src"}, f"its edit: {why}")
    m.edit(why["edit"])
    why = m.tool("probe_pipeline_metrics")["explanation"]
    check(why and why["kind"] == "fine" and why["edit"] is None, f"after it: {why}")


def media(m, folder):
    print("-- a file it wrote: what is in it")
    file = os.path.join(folder, "a.wav")
    check("cannot read" in m.no("inspect_media", path=file), "none yet")
    m.edit({"op": "clear"}, {"op": "add_gst_launch", "description": f"audiotestsrc num-buffers=10 ! audio/x-raw,rate=8000,channels=1 ! wavenc ! filesink location={file}"})
    check(m.tool("probe_pipeline_metrics", durationMs=5000)["status"] == "eos", "written")
    before = os.stat(file).st_mtime_ns
    check(file + " is there already" in m.no("probe_pipeline_metrics"), "it does not go over it unasked")
    check(os.stat(file).st_mtime_ns == before, "the file is as it was")
    check(m.tool("probe_pipeline_metrics", durationMs=5000, overwrite=True)["status"] == "eos", "told to, it does")
    os.rename(file, os.path.join(folder, "part-00007.wav"))
    sink = next(e["name"] for e in m.tool("get_pipeline_state")["graph"]["elements"] if e["factory"] == "filesink")
    m.edit({"op": "set_property", "element": sink, "property": "location", "value": os.path.join(folder, "part-%05d.wav")})
    check("part-00007.wav is there already" in m.no("probe_pipeline_metrics"), "one of a recorder's many")
    os.rename(os.path.join(folder, "part-00007.wav"), file)
    found = m.tool("inspect_media", path=file)
    check(found["status"] == "eos" and found["bytes"] == os.path.getsize(file) and len(found["streams"]) == 1, f"{found}")
    check("rate=(int)8000" in found["streams"][0]["caps"] and found["streams"][0]["buffers"] > 0, f"{found}")


def catalog(m):
    print("-- the installed elements")
    found = m.tool("search_elements", query="videotestsrc")
    check(found["elements"][0]["factory"] == "videotestsrc" and found["total"] >= 1, "the exact name comes first")
    found = m.tool("search_elements", query="test", role="source", caps="audio/x-raw", limit=200)["elements"]
    check("audiotestsrc" in [e["factory"] for e in found] and "videotestsrc" not in [e["factory"] for e in found], "caps")
    info = m.tool("inspect_element", factory="tee")
    check({t["name"] for t in info["padTemplates"]} == {"sink", "src_%u"}, "inspect_element")
    check("nosuch" in m.no("inspect_element", factory="nosuch"), "one that is not there")


def ending(bin, folder):
    print("-- the input ends while something runs: it is answered; SIGTERM: it is not waited for")
    ask = {"name": "probe_pipeline_metrics", "arguments": {"durationMs": 1000}}
    m = Mcp(bin, folder)
    m.edit({"op": "add_gst_launch", "description": "videotestsrc is-live=true ! fakesink"})
    m.send("tools/call", ask, "last")
    code, rest, _ = m.end()
    check(code == 0 and [r["id"] for r in rest] == ["last"], f"answered: {code} {rest}")

    m = Mcp(bin, folder)
    m.edit({"op": "add_gst_launch", "description": "videotestsrc is-live=true ! fakesink"})
    ask["arguments"]["durationMs"] = 15000
    m.send("tools/call", ask, "last")
    time.sleep(0.5)
    children = subprocess.run(["pgrep", "-P", str(m.process.pid)], capture_output=True, text=True).stdout.split()
    check(children, "the engine's workers")
    began = time.time()
    m.process.send_signal(signal.SIGTERM)
    check(m.process.wait(timeout=15) == 0 and time.time() - began < 8, "stopped")
    time.sleep(0.2)
    check(not [c for c in children if os.path.exists(f"/proc/{c}")], "and nothing is left running")


def main():
    bin, folder = sys.argv[1], tempfile.mkdtemp(prefix="gps-mcp-")
    try:
        m = Mcp(bin, folder)
        two_branches(m)
        refusals(m)
        launch(m, bin, folder)
        measuring(m)
        media(m, folder)
        catalog(m)
        slow(m)
        code, rest, _ = m.end()
        check(code == 0 and not rest, "a clean end")
        ending(bin, folder)
    finally:
        shutil.rmtree(folder)
    sys.exit(mcp.finish("cli_mcp_pipeline_test"))


if __name__ == "__main__":
    main()
