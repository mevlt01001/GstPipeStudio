"""gps-import: what the window relies on:
the usage errors, warnings, a path it cannot write, and that gps-run plays what it wrote."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

KEYS = ["status", "message", "nativeName", "elements", "links", "warnings", "reader"]
USAGE = 'gps-import --output <pipeline.conf> [--probe-ms N] "<pipeline description>"'
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def main():
    bin_dir = sys.argv[1]
    tmp = tempfile.mkdtemp(prefix="gps-import-")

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
        check((d["status"], d["message"], d["elements"], d["links"], d["warnings"], d["reader"]) ==
              ("ok", "", 6, 6, [], "gstreamer"), f"reply: {d}")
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

        # what an import goes over is kept beside it
        kept = [os.path.join(where, f) for where, _, files in os.walk(os.path.join(tmp, "new", "deep", ".gpsstudio")) for f in files]
        check(len(kept) == 1 and "next=7" in open(kept[0]).read(), f"the file it went over: {kept}")

        # what a probe meets is a warning, the document is still written
        out = os.path.join(tmp, "w.conf")
        code, d = tool("gps-import", "--output", out, "--probe-ms", "1000", "filesrc location=/nonexistent/x ! decodebin ! fakesink")
        check(code == 0 and d["elements"] == 3 and any(w.startswith("probe stopped: ") for w in d["warnings"]), f"warning: {code} {d}")

        # what is not installed is named, and the pipeline is there to see
        code, d = tool("gps-import", "--output", out, "gst-launch-1.0 videotestsrc ! 'video/x-raw,width=64' ! no_such_xyz a=1 ! fakesink")
        conf = open(out).read()
        check(code == 0 and (d["elements"], d["links"], d["reader"], [a["element"] for a in d["notInstalled"]]) ==
              (3, 2, "text", ["no_such_xyz"]) and any("no_such_xyz" in w for w in d["warnings"]), f"not installed: {code} {d}")
        check("\nfactory=no_such_xyz\nprop.a=1\n" in conf and "width=(int)64" in conf, f"as the text says: {conf}")

        # no pipeline, or nowhere to write it: 1, and the old file is left alone
        before = open(out).read()
        for text in ("videotestsrc no_such=1 ! fakesink", "queue name=q ! identity ! q.", "videotestsrc ! ( identity ! fakesink", "  "):
            code, d = tool("gps-import", "--output", out, text)
            check(code == 1 and list(d) == KEYS and d["status"] == "error" and d["message"], f"{text}: {code} {d}")
            check((d["nativeName"], d["elements"], d["links"], d["warnings"]) == ("", 0, 0, []), f"{text}: the rest is empty: {d}")
        check(open(out).read() == before, "a failed import writes nothing")
        bad = os.path.join(out, "x.conf")  # a file as a folder
        code, d = tool("gps-import", "--output", bad, "videotestsrc ! fakesink")
        check(code == 1 and d["message"].startswith("cannot write " + bad), f"unwritable: {code} {d}")

        # usage
        for args in ([], ["a ! b"], ["--output", out], ["--output", out, "--nope", "a"],
                     ["a ! b", "--output"], ["--output", out, "a", "--probe-ms"]):
            code, d = tool("gps-import", *args)
            check(code == 2 and d == {"error": USAGE}, f"usage {args}: {code} {d}")
        # A shell without quotes hands on every word by itself.
        for args in (["--output", "a.conf", "videotestsrc", "!", "fakesink"], ["videotestsrc", "!", "--output", "a.conf", "fakesink"]):
            code, d = tool("gps-import", *args)
            check(code == 2 and d["error"].endswith(": gps-import --output a.conf 'videotestsrc ! fakesink'"), f"{args}: {code} {d}")
        # The command it offers is typed into the same shell, and gives what was meant.
        def typed(command):
            p = subprocess.run(["bash", "-c", command], capture_output=True, text=True, timeout=60, cwd=tmp,
                               env={**os.environ, "PATH": bin_dir + ":" + os.environ["PATH"]})
            return p.returncode, json.loads(p.stdout)
        for value, meant in (('"Hello big world"', "Hello big world"), (r'''"It's \"so\" big"''', '''It's "so" big'''),
                             ("'a ! b | c'", "a ! b | c"), ("plain", "plain")):
            code, d = typed(f"gps-import --output 'my file.conf' --probe-ms 5 videotestsrc ! 'video/x-raw, width=64' ! filesink location={value}")
            offered = d["error"].partition("arrives: ")[2]
            check(code == 2 and offered.startswith("gps-import --output 'my file.conf' --probe-ms 5 "), f"offered: {code} {d}")
            code, d = typed(offered)
            conf = open(os.path.join(tmp, "my file.conf")).read() if code == 0 else ""
            check((d.get("elements"), d.get("links"), d.get("warnings")) == (2, 1, []) and f"\nprop.location={meant}\n" in conf and
                  "width=(int)64" in conf, f"{offered}: {code} {d}\n{conf}")
        for ms in ("-1", "10001", "x", ""):
            code, d = tool("gps-import", "--output", out, "--probe-ms", ms, "videotestsrc ! fakesink")
            check(code == 2 and d == {"error": "--probe-ms must be 0–10000"}, f"probe {ms!r}: {code} {d}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("cli_import_extra_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


sys.exit(main())
