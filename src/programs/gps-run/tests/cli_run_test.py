"""gps-run: the JSON it prints, exit codes (0 eos, 1 failure, 2 usage or no such file, 3 refused), parameters, SIGINT."""
import json
import os
import re
import signal
import socket
import subprocess
import sys
import time

from clitest import *

RESULT = {"status": lambda v: v in ("eos", "error", "timeout", "interrupted", "refused"), "message": is_str, "ms": is_num}
CAPS = "video/x-raw, format=(string)I420, width=(int)16, height=(int)16"
FRAME = 384


def recorder(t, name, frames, out, extra_src=None):
    src = {"num-buffers": frames}
    src.update(extra_src or {})
    return t.write(name, conf([("src", "videotestsrc", src), ("out", "filesink", {"location": out})],
                              [("src", "src", "out", "sink", CAPS)], exposed=[("frames", "src.num-buffers")]))


def size(path):
    return os.path.getsize(path) if os.path.exists(path) else -1


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    try:
        # ---- eos, exit 0
        out = t.path("a.raw")
        plan = recorder(t, "rec.conf", 3, out)
        code, d, err = t.json("gps-run", plan)
        check_eq(code, 0, "eos exit")
        has_types(d, RESULT, "result")
        check_eq((d["status"], d["message"]), ("eos", ""), "eos result")
        check_eq(size(out), 3 * FRAME, "plan value used")

        # ---- exposed parameter overrides
        out = t.path("b.raw")
        plan = recorder(t, "rec2.conf", 1000000, out)
        code, d, err = t.json("gps-run", plan, "frames=5")
        check_eq((code, d["status"]), (0, "eos"), "parameter run")
        check_eq(size(out), 5 * FRAME, "parameter value used")
        code, d, err = t.json("gps-run", "frames=7", plan, "--timeout-ms", "20000")  # any order
        check_eq((code, d["status"]), (0, "eos"), "parameter before file")
        check_eq(size(out), 7 * FRAME, "second parameter run")

        # ---- bad parameter value: a failure with the element and property named, exit 1
        code, d, err = t.json("gps-run", plan, "frames=abc")
        check_eq((code, d["status"]), (1, "error"), "bad parameter value")
        check(d["message"].startswith("src.num-buffers: 'abc' is not valid, "), f"message {d['message']}")
        code, d, err = t.json("gps-run", plan, "frames=")
        check_eq((code, d["status"]), (1, "error"), "empty parameter value")

        # ---- unknown parameter: usage error, exit 2
        code, d, err = t.json("gps-run", plan, "nope=1")
        check_eq(code, 2, "unknown parameter exit")
        check(is_str(d.get("error")) and d["error"].startswith("unknown parameter: nope. This pipeline has these: "),
              f"unknown parameter text: {d}")

        # ---- refused: free src pad, exit 3
        free = t.write("free.conf", conf([("v", "videotestsrc", {"num-buffers": 3}), ("c", "videoconvert", {})], [("v", "src", "c", "sink")]))
        code, d, err = t.json("gps-run", free)
        check_eq((code, d["status"]), (3, "refused"), "refused")
        check("c.src" in d["message"], "refused names the pad")

        # ---- a camera that never answers is named, however short the run
        with socket.create_server(("127.0.0.1", 0)) as mute:
            url = f"rtsp://127.0.0.1:{mute.getsockname()[1]}/x"
            camera = t.write("camera.conf", conf([("cam", "rtspsrc", {"location": url}), ("k", "fakesink", {})],
                                                 [("cam", "stream_%u#0", "k", "sink")]))
            code, d, err = t.json("gps-run", camera, "--timeout-ms", "1500")
            check_eq(code, 1, "a silent camera's exit")
            check(re.fullmatch(r"Nothing came from cam in [\d.]+ s\. Is the camera on, and is its address right\?", d["message"]),
                  f"a silent camera: {d}")

        # ---- nothing in it: not played, exit 3
        code, d, err = t.json("gps-run", t.write("empty.conf", conf([], [])))
        check_eq((code, d["status"]), (3, "refused"), "an empty pipeline")
        check("add an element" in d["message"], f"an empty pipeline: {d}")

        # ---- error at run time, exit 1
        bad = t.write("bad.conf", conf([("f", "filesrc", {"location": "/nonexistent/x.avi"}), ("k", "fakesink", {})], [("f", "src", "k", "sink")]))
        code, d, err = t.json("gps-run", bad)
        check_eq((code, d["status"]), (1, "error"), "run error")
        check(d["message"].startswith("f: "), f"run error message {d['message']}")

        # ---- malformed / missing conf: a failure as a result, exit 1; 2 when there is no such file
        code, d, err = t.json("gps-run", t.write("junk.conf", "junk\n"))
        check_eq((code, d["status"]), (1, "error"), "malformed")
        check("junk.conf" in d["message"], "malformed names the file")
        code, d, err = t.json("gps-run", t.path("none.conf"))
        check_eq((code, d["status"]), (2, "error"), "missing file")

        # ---- usage
        for args in ([], ["--timeout-ms", "5"], [plan, "--timeout-ms", "x"], [plan, "extra.conf"], [plan, "--bogus"]):
            code, d, err = t.json("gps-run", *args)
            check_eq(code, 2, f"usage exit for {args}")

        # ---- timeout, exit 1
        live = t.write("live.conf", conf([("src", "videotestsrc", {"is-live": "true"}), ("k", "fakesink", {})], [("src", "src", "k", "sink")]))
        begin = time.time()
        code, d, err = t.json("gps-run", live, "--timeout-ms", "700")
        check_eq((code, d["status"]), (1, "timeout"), "timeout")
        check(700 <= d["ms"] < 4000 and time.time() - begin < 6, f"timeout took {d['ms']}")

        # ---- SIGINT becomes EOS: status interrupted, the file is finished, exit 1
        out = t.path("live.raw")
        livefile = recorder(t, "livefile.conf", -1, out, {"is-live": "true"})
        p = subprocess.Popen([os.path.join(t.bin, "gps-run"), livefile], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        deadline = time.time() + 15
        while time.time() < deadline and size(out) < FRAME * 3:  # wait until it really records
            time.sleep(0.1)
        check(size(out) >= FRAME * 3, "live run records before the signal")
        p.send_signal(signal.SIGINT)
        stdout, stderr = p.communicate(timeout=15)
        d = json.loads(stdout.strip().split("\n")[-1])
        check_eq(len(stdout.strip().split("\n")), 1, "SIGINT: one JSON line")
        check_eq((p.returncode, d["status"]), (1, "interrupted"), "SIGINT result")
        check(size(out) % FRAME == 0 and size(out) >= 3 * FRAME, f"file holds whole frames only: {size(out)}")
        check(d["ms"] < 10000, "SIGINT ended promptly")
        # SIGTERM does the same
        p = subprocess.Popen([os.path.join(t.bin, "gps-run"), live], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        time.sleep(1.5)
        p.send_signal(signal.SIGTERM)
        stdout, stderr = p.communicate(timeout=15)
        check_eq((p.returncode, json.loads(stdout.strip())["status"]), (1, "interrupted"), "SIGTERM result")

        # ---- an element that never comes back from its start: the time given still ends it, and it says why
        blocks = t.write("blocks.conf", conf([("src", "videotestsrc", {}), ("x", "gpstestsound", {"at-start": "blocks"}), ("k", "fakesink", {})],
                                             [("src", "src", "x", "sink"), ("x", "src", "k", "sink")]))
        env = dict(os.environ, GST_PLUGIN_PATH=sys.argv[3], GST_REGISTRY_1_0=t.path("registry.bin"))
        t.run("gps-inspect", "version", env=env, timeout=120)  # looks through every plugin once: seconds, where there are many
        # one that never lets go: what was found is told all the same, by each of the three
        stays = t.write("stays.conf", conf([("src", "videotestsrc", {"num-buffers": 3}), ("x", "gpstestsound", {"at-start": "stays"}), ("k", "fakesink", {})],
                                           [("src", "src", "x", "sink"), ("x", "src", "k", "sink")]))
        begin = time.time()
        staying = {tool: subprocess.Popen([os.path.join(t.bin, tool), stays], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
                   for tool in ("gps-check", "gps-run", "gps-monitor")}
        for tool, p in staying.items():
            stdout, stderr = p.communicate(timeout=40)
            d = json.loads(stdout.strip().split("\n")[-1])
            check_eq((p.returncode, d["status"]), (0, "ok" if tool == "gps-check" else "eos"), f"{tool}: an element that never stops")
            check("by force" in stderr and time.time() - begin < 30, f"{tool}: {time.time() - begin:.1f} s {stderr[-200:]}")
        gps_run = [os.path.join(t.bin, "gps-run"), blocks]
        timed = subprocess.Popen(gps_run + ["--timeout-ms", "300"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
        # ---- Ctrl+C twice ends it at once
        p = subprocess.Popen(gps_run, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
        time.sleep(1.5)
        begin = time.time()
        p.send_signal(signal.SIGINT)
        time.sleep(0.3)
        check(p.poll() is None, "one Ctrl+C asks it to end")
        p.send_signal(signal.SIGINT)
        p.communicate(timeout=15)
        check(p.returncode == -signal.SIGINT and time.time() - begin < 2, f"two end it: {p.returncode}")
        stdout, _ = timed.communicate(timeout=20)
        d = json.loads(stdout.strip())
        check(timed.returncode == 1 and d["status"] == "error" and "hangs" in d["message"], f"a start that hangs: {timed.returncode} {d}")

        # ---- a person at a terminal reads how it goes and how it ended
        plan = recorder(t, "seen.conf", 3, t.path("d.raw"))
        code, seen = t.at_terminal("gps-run", plan)
        check(code == 0 and re.fullmatch(rf"Running {plan}\. Ctrl\+C ends it\.\n✓ Played to its end in [\d.]+ m?s\.\n", seen), f"in words: {seen!r}")
        code, seen = t.at_terminal("gps-run", live, stop_at="Running")
        check(code == 1 and re.search(r"it\.\nEnding: what it writes is finished first\. Ctrl\+C again ends it at once\.\n✓ Stopped after [\d.]+ m?s\.\n$", seen), f"Ctrl+C: {seen!r}")
        code, seen = t.at_terminal("gps-run", "--json", plan, log=t.path("log.txt"))
        check_eq((code, json.loads(seen)["status"]), (0, "eos"), "--json on a terminal")
    finally:
        t.cleanup()
    return finish("cli_run_test")


sys.exit(main())
