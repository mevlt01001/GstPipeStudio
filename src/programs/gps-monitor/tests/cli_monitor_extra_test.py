"""gps-monitor: what the window and the MCP tool rely on: the sample's keys, SIGTERM, the exit codes, a bad file, a template, a plugin printing to stdout."""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile

KEYS = ["element", "ageMs", "queueMs", "queueFull", "processingMs", "pendingMs", "waitingMs", "processingCycles", "dropRatePercent",
        "qosProcessed", "qosDropped", "lostBuffers", "inputBuffers", "outputBuffers", "inThread", "outThread"]
failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def main():
    exe = sys.argv[1]
    tmp = tempfile.mkdtemp(prefix="gps-monitor-")

    def conf(name, text, header="[gstpipestudio]\nversion=1\n\n"):
        path = os.path.join(tmp, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(header + text)
        return path

    def run(*args):
        p = subprocess.run([exe, *args], capture_output=True, text=True, errors="replace", timeout=60)
        return p.returncode, [json.loads(l) for l in p.stdout.split("\n") if l]

    src = "[element:v]\nfactory=videotestsrc\n{}\n"
    sink = "[element:k]\nfactory=fakesink\n{}\n"
    link = "[link:0]\nsrc=v\nsrcpad=src\nsink=k\nsinkpad=sink\n"
    try:
        # a live run ended by SIGTERM, as the GUI and the MCP tool end it: samples as they come, then "interrupted"
        live = conf("live.conf", src.format("prop.is-live=true\n") + sink.format("") + link)
        p = subprocess.Popen([exe, live], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        first = json.loads(p.stdout.readline())  # it comes while the run goes on
        check(p.poll() is None, "a sample comes before the run ends")
        p.send_signal(signal.SIGTERM)
        rest = [json.loads(l) for l in p.stdout.read().split("\n") if l]
        code = p.wait(timeout=10)
        check(code == 0 and rest and rest[-1].get("status") == "interrupted", f"SIGTERM: {code} {rest[-1:]}")
        samples = [first] + rest[:-1]
        check(all(s.get("type") == "sample" and s["elapsedMs"] > 0 for s in samples), "every line but the last is a sample")
        check([e["element"] for e in first["elements"]] == ["v", "k"], f"elements in plan order: {first['elements']}")
        check(all(list(e) == KEYS for s in samples for e in s["elements"]), f"keys: {list(first['elements'][0])}")
        check(first["elements"][0]["queueMs"] is None and first["elements"][1]["pendingMs"] is None, "unknown numbers are null")
        check(sum(s["elements"][0]["outputBuffers"] for s in samples) > 0, "buffers are counted")

        code, lines = run(live, "--timeout-ms", "400")
        check(code == 0 and lines[-1].get("status") == "timeout", f"timeout: {code} {lines[-1:]}")
        check(lines[-1]["explanation"] is None, "too short to say what sets the pace")
        code, lines = run(live, "--timeout-ms", "2600")
        why = lines[-1]["explanation"]
        check(code == 0 and why["kind"] == "fine" and why["what"].startswith("It keeps up."), f"what sets the pace: {why}")

        # refused and error are 1 (gps-run says 3 for refused); refused before it played: no sample
        code, lines = run(conf("free.conf", src.format("")))
        check(code == 1 and [l.get("status") for l in lines] == ["refused"], f"refused: {code} {lines}")
        code, lines = run(conf("none.conf", "[element:x]\nfactory=no_such_element_xyz\n"))
        check(code == 1 and [l.get("status") for l in lines] == ["error"], f"error: {code} {lines}")

        # a bad file and bad usage are 2 with one {"error"} line; the message has no path in front
        missing = os.path.join(tmp, "missing.conf")
        code, lines = run(missing)
        check(code == 2 and lines == [{"error": "cannot read " + missing}], f"missing file: {code} {lines}")
        code, lines = run(conf("bad.conf", "[gstpipestudio]\nversion=1\nnonsense\n", header=""))
        check(code == 2 and len(lines) == 1 and lines[0].get("error", "").startswith("line 3: "), f"bad file: {code} {lines}")
        for args in ([], [live, "n=3"], [live, "--timeout-ms"], [live, "--timeout-ms", "x"]):
            code, lines = run(*args)
            check(code == 2 and len(lines) == 1 and "error" in lines[0], f"usage {args[1:]}: {code} {lines}")

        # a template reference; a plugin that prints to stdout cannot break the lines (json.loads above reads each)
        conf("templates/cam.conf", src.format("prop.num-buffers=3\n"))
        plan = conf("tmpl.conf", "[template:c#1]\ntemplate=cam\n\n" + sink.format("prop.dump=true\n")
                    + "[link:0]\nsrc=c#1\nsrcpad=v.src\nsink=k\nsinkpad=sink\n")
        code, lines = run(plan)
        check(code == 0 and lines[-1].get("status") == "eos" and lines[0].get("type") == "sample", f"template: {code} {lines[-1:]}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("cli_monitor_extra_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


sys.exit(main())
