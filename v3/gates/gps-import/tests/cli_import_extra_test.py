"""gps-import: what v2's test leaves out of its contract (docs/v3/step3-metrics-import.md §1.2) and the GUI relies on:
the usage errors, warnings, a path it cannot write, and that gps-run plays what it wrote."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

KEYS = ["status", "message", "nativeName", "elements", "links", "warnings"]
USAGE = "gps-import --output <pipeline.conf> [--probe-ms N] <pipeline description>"
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def main():
    bin_dir = sys.argv[1]
    tmp = tempfile.mkdtemp(prefix="gps-v3-import-")

    def tool(name, *args):
        p = subprocess.run([os.path.join(bin_dir, name), *args], capture_output=True, text=True, errors="replace", timeout=60)
        lines = [json.loads(l) for l in p.stdout.split("\n") if l]
        check(len(lines) == 1, f"{name} {args}: one line, got {lines}")
        return p.returncode, lines[0] if lines else {}

    try:
        # written into folders that do not exist yet, and gps-run plays it (a fold, two branches, a mixer)
        out = os.path.join(tmp, "new", "deep", "a.conf")
        text = ("GST_DEBUG=0 gst-launch-1.0 -e \\\n videotestsrc num-buffers=3 ! video/x-raw,width=32,height=32 ! tee name=t "
                "t. ! queue ! mix.sink_0 t. ! queue ! mix.sink_1 compositor name=mix ! fakesink sync=false")
        code, d = tool("gps-import", "--output", out, "--probe-ms", "1000", text)
        check(code == 0 and list(d) == KEYS, f"keys: {code} {d}")
        check((d["status"], d["message"], d["elements"], d["links"], d["warnings"]) == ("ok", "", 6, 6, []), f"reply: {d}")
        conf = open(out).read()
        check("\nname=" + d["nativeName"] + "\n" in conf and "\nnext=7\n" in conf, f"header:\n{conf[:120]}")
        check("width=(int)32" in conf and "capsfilter" not in conf, "the caps filter became the link's caps")
        code, d = tool("gps-run", out, "--timeout-ms", "20000")
        check(code == 0 and d["status"] == "eos", f"gps-run: {code} {d}")

        # a mixer pad's place and a sink's sync are written into the document, and gps-run takes them
        code, d = tool("gps-import", "--output", out, "videotestsrc num-buffers=3 ! mix.sink_0 "
                       "compositor name=mix sink_0::xpos=100 ! fakesink sync=true")
        conf = open(out).read()
        check("\npadprop.xpos=100\n" in conf and "\nprop.sync=true\n" in conf, f"values: {conf}")
        code, d = tool("gps-run", out, "--timeout-ms", "20000")
        check(code == 0 and d["status"] == "eos", f"gps-run: {code} {d}")

        # what a probe meets is a warning, the document is still written
        out = os.path.join(tmp, "w.conf")
        code, d = tool("gps-import", "--output", out, "--probe-ms", "1000", "filesrc location=/nonexistent/x ! decodebin ! fakesink")
        check(code == 0 and d["elements"] == 3 and any(w.startswith("probe stopped: ") for w in d["warnings"]), f"warning: {code} {d}")

        # no pipeline, or nowhere to write it: 1, and the old file is left alone
        before = open(out).read()
        for text in ("no_such_element_xyz ! fakesink", "queue name=q ! identity ! q.", "videotestsrc ! ( identity ) ! fakesink", "  "):
            code, d = tool("gps-import", "--output", out, text)
            check(code == 1 and list(d) == KEYS and d["status"] == "error" and d["message"], f"{text}: {code} {d}")
            check((d["nativeName"], d["elements"], d["links"], d["warnings"]) == ("", 0, 0, []), f"{text}: the rest is empty: {d}")
        check(open(out).read() == before, "a failed import writes nothing")
        bad = os.path.join(out, "x.conf")  # a file as a folder
        code, d = tool("gps-import", "--output", bad, "videotestsrc ! fakesink")
        check(code == 1 and d["message"].startswith("cannot write " + bad), f"unwritable: {code} {d}")

        # usage
        for args in ([], ["a ! b"], ["--output", out], ["--output", out, "a", "b"], ["--output", out, "--nope", "a"],
                     ["a ! b", "--output"], ["--output", out, "a", "--probe-ms"]):
            code, d = tool("gps-import", *args)
            check(code == 2 and d == {"error": USAGE}, f"usage {args}: {code} {d}")
        for ms in ("-1", "10001", "x", ""):
            code, d = tool("gps-import", "--output", out, "--probe-ms", ms, "videotestsrc ! fakesink")
            check(code == 2 and d == {"error": "--probe-ms must be 0–10000"}, f"probe {ms!r}: {code} {d}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("cli_import_extra_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


sys.exit(main())
