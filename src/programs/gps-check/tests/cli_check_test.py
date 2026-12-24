"""gps-check: the JSON it prints, exit codes, malformed input, --timeout-ms, SIGTERM (the GUI's Cancel)."""
import json
import os
import signal
import subprocess
import sys
import time

from clitest import *

PAD = {"element": is_str, "pad": is_str, "identity": is_str, "template": is_str,
       "presence": lambda v: v in ("always", "sometimes", "request"), "isSrc": is_bool, "linked": is_bool,
       "temporaryEnd": is_bool, "unknownData": is_bool, "spare": is_bool, "caps": is_str, "allowed": is_str,
       "allowedStructures": lambda v: isinstance(v, list)}
RESULT = {"status": lambda v: v in ("ok", "error", "timeout", "pad-missing"), "message": is_str, "errorElement": is_str,
          "ms": is_num, "pads": lambda v: isinstance(v, list), "missing": lambda v: isinstance(v, list) and all(is_str(x) for x in v),
          "refused": lambda v: isinstance(v, list) and all(is_str(x) for x in v),
          "diagnostics": lambda v: isinstance(v, list), "part": is_bool, "complete": is_bool}


def pad(d, element, identity, src=True):
    for p in d["pads"]:
        if p["element"] == element and p["identity"] == identity and p["isSrc"] == src:
            return p
    return None


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    av = t.path("av.avi")
    try:
        # ---- a demux plan: Always, Sometimes pads, temporary ends
        plan = t.write("demux.conf", conf(
            [("file", "filesrc", {"location": av}), ("dm", "avidemux", {})],
            [("file", "src", "dm", "sink")]))
        code, d, err = t.json("gps-check", plan)
        check_eq(code, 0, "update exit")
        has_types(d, RESULT, "result")
        check_eq(d["status"], "ok", "status")
        check_eq(d["message"], "", "message")
        check(d["ms"] > 0, "ms")
        check_eq(d["complete"], False, "complete (two free pads)")
        for i, p in enumerate(d["pads"]):
            has_types(p, PAD, f"pads[{i}]")
        v = pad(d, "dm", "video_%u#0")
        check(v and v["template"] == "video_%u" and v["presence"] == "sometimes" and v["temporaryEnd"] and not v["linked"], "video pad")
        check(v and v["caps"].startswith("image/jpeg"), "video caps")
        check(v and v["allowedStructures"] and v["allowedStructures"][0]["media"] == "image/jpeg", "allowedStructures")
        for k, s in enumerate(v["allowedStructures"] if v else []):
            check_eq(sorted(s.keys()), ["features", "fields", "media"], "structure keys")
        a = pad(d, "dm", "audio_%u#0")
        check(a and a["caps"].startswith("audio/x-raw"), "audio caps")
        f = pad(d, "file", "src")
        check(f and f["linked"] and not f["temporaryEnd"], "file pad linked")
        s = pad(d, "dm", "sink", src=False)
        check(s and s["linked"] and not s["isSrc"], "sink pad is reported")
        check("PLAYING" in err and "temporary end" in err, "log lines on stderr")

        # ---- complete plan, exit code and flag
        done = t.write("done.conf", conf(
            [("v", "videotestsrc", {"num-buffers": 5}), ("k", "fakesink", {})], [("v", "src", "k", "sink")]))
        code, d, err = t.json("gps-check", done)
        check_eq((code, d["status"], d["complete"]), (0, "ok", True), "complete plan")

        # ---- errors are results: exit 0, status error, the element named
        bad = t.write("badfile.conf", conf(
            [("f", "filesrc", {"location": "/nonexistent/none.avi"}), ("dm", "avidemux", {})], [("f", "src", "dm", "sink")]))
        code, d, err = t.json("gps-check", bad)
        check_eq(code, 0, "error result exit")
        has_types(d, RESULT, "error result")
        check_eq((d["status"], d["errorElement"]), ("error", "f"), "error result")
        check(d["message"] != "", "error message")

        wrong = t.write("badvalue.conf", conf([("a", "audiotestsrc", {"volume": 5})], []))
        code, d, err = t.json("gps-check", wrong)
        check_eq((code, d["status"], d["errorElement"]), (0, "error", "a"), "bad value result")
        check(d["message"].startswith("a.volume: '5' is not valid, "), f"bad value message: {d['message']}")

        code, d, err = t.json("gps-check", t.write("nofactory.conf", conf([("x", "no_such_factory_xyz", {})], [])))
        check_eq((code, d["status"], d["errorElement"]), (0, "error", "x"), "unknown factory result")

        # ---- not installed: every one of them is named with its package, and one command brings them all
        core_only = {"GST_PLUGIN_SYSTEM_PATH_1_0": "", "GST_REGISTRY_1_0": t.path("core.reg")}
        absent = t.write("absent.conf", conf(
            [("v", "videotestsrc", {}), ("e", "x264enc", {}), ("k", "fakesnk", {})], [("v", "src", "e", "sink"), ("e", "src", "k", "sink")]))
        code, d, err = t.json("gps-check", absent, env=core_only)
        check_eq((code, d["status"], d["errorElement"]), (0, "error", "v"), "not installed")
        check_eq([(a["element"], a["package"], a["similar"]) for a in d["notInstalled"]],
                 [("videotestsrc", "gstreamer1.0-plugins-base", ""), ("x264enc", "gstreamer1.0-plugins-ugly", ""), ("fakesnk", "", "fakesink")],
                 "what is not installed")
        check_eq(d["install"], "sudo apt install gstreamer1.0-plugins-base gstreamer1.0-plugins-ugly", "one command for all")
        check_eq([p["element"] for p in d["diagnostics"]], ["v", "e", "k"], "a problem at each element")
        check(d["diagnostics"][1]["message"].endswith("gstreamer1.0-plugins-ugly: sudo apt install gstreamer1.0-plugins-ugly"),
              f"it says what to do: {d['diagnostics'][1]}")

        # ---- pad-missing
        po = t.write("padmissing.conf", conf(
            [("f", "filesrc", {"location": t.path("video_only.avi")}), ("dm", "avidemux", {}), ("q", "queue", {}), ("k", "fakesink", {})],
            [("f", "src", "dm", "sink"), ("dm", "audio_%u#0", "q", "sink"), ("q", "src", "k", "sink")]))
        code, d, err = t.json("gps-check", po)
        check_eq((code, d["status"], d["missing"], d["complete"]), (0, "pad-missing", ["dm.audio_%u#0"], False), "pad-missing")

        # ---- refused: the sink does not wait, so the status stays ok and the refusal is listed
        rf = t.write("refused.conf", conf(
            [("v", "videotestsrc", {"num-buffers": 5}), ("k", "fakesink", {"async": "false"})],
            [("v", "src", "k", "sink", "audio/x-raw")]))
        code, d, err = t.json("gps-check", rf)
        check_eq((code, d["status"], d["complete"]), (0, "ok", False), "refused result")
        check(len(d["refused"]) == 1 and d["refused"][0].startswith("v.src -> k.sink: "), f"refused list {d['refused']}")

        # ---- unknown data
        ud = t.write("unknown.conf", conf([("f", "filesrc", {"location": t.path("random.bin")})], []))
        code, d, err = t.json("gps-check", ud)
        check_eq((code, d["status"]), (0, "ok"), "unknown data result")
        p = pad(d, "f", "src")
        check(p and p["unknownData"] and p["temporaryEnd"], "unknown data pad")

        # ---- a check writes nothing: not to the file a sink names, not to its own stdout
        film = t.write("film.raw", "someone's film")
        for sink, props in (("filesink", {"location": film}), ("fdsink", {}), ("fdsink", {"fd": 1})):
            code, d, err = t.json("gps-check", t.write("sink.conf", conf(
                [("v", "videotestsrc", {"num-buffers": 5}), ("k", sink, props)], [("v", "src", "k", "sink")])))
            check_eq((code, d["status"], d["complete"]), (0, "ok", True), f"{sink} {props}")
        with open(film) as f:
            check_eq(f.read(), "someone's film", "the file is as it was")
        code, d, err = t.json("gps-check", t.write("noplace.conf", conf(
            [("v", "videotestsrc", {"num-buffers": 5}), ("k", "filesink", {})], [("v", "src", "k", "sink")])))
        check_eq((d["status"], d["errorElement"], d["message"]), ("error", "k", "k has no file: set its location"), "no place")

        # ---- a person at a terminal reads words, and no log between them; --json is for a program there
        good = t.write("good.conf", conf([("v", "videotestsrc", {"num-buffers": 5}), ("k", "fakesink", {})],
                                         [("v", "src", "k", "sink", "video/x-raw,format=I420,width=16,height=8")]))
        code, seen = t.at_terminal("gps-check", good)
        check_eq((code, seen), (0, "✓ Every link agrees on a format. Ready to run.\n\n  v → k   16×8, I420, 30 fps\n"), "in words")
        log = t.path("log.txt")
        code, seen = t.at_terminal("gps-check", "--json", good, log=log)
        check_eq((code, json.loads(seen)["status"]), (0, "ok"), "--json on a terminal")
        code, seen = t.at_terminal("gps-check", good, log=log)
        with open(log) as f:
            check("PLAYING" in f.read() and seen.startswith("✓"), "the log can still be kept")
        code, d, err = t.json("gps-check", good, "--json")
        check_eq((code, d["status"]), (0, "ok"), "--json for a program changes nothing")
        code, seen = t.at_terminal("gps-check", t.path("none.conf"))
        check_eq((code, seen), (2, f"✗ cannot read {t.path('none.conf')}\n"), "no such file, in words")
        code, seen = t.at_terminal("gps-check")
        check_eq((code, seen), (2, "gps-check <pipeline.conf> [--timeout-ms N] [--json]\n"), "wrong arguments, in words")

        # ---- no source in it: a part, said at once and not as a mistake
        part = t.write("part.conf", conf([("small", "videoscale", {}), ("colour", "videobalance", {"saturation": 0})],
                                         [("small", "src", "colour", "sink", "video/x-raw,width=160,height=120")]))
        code, d, err = t.json("gps-check", part)
        check_eq((code, d["status"], d["part"], d["complete"]), (0, "ok", True, False), "a part")
        check(d["ms"] < 5000, f"nothing is waited for: {d['ms']} ms")
        code, seen = t.at_terminal("gps-check", part)
        check(code == 0 and seen.startswith("✓ This is a part: small.sink is free for what comes in, colour.src for what goes out. "), seen)
        check(seen.count("\n") == 1, f"no table of links nothing passed: {seen}")

        # ---- --timeout-ms
        stall = t.write("stall.conf", conf(
            [("v", "videotestsrc", {"num-buffers": 30}), ("t", "tee", {}, {"src_%u": 2}), ("k1", "fakesink", {}), ("k2", "fakesink", {})],
            [("v", "src", "t", "sink"), ("t", "src_%u#0", "k1", "sink"), ("t", "src_%u#1", "k2", "sink")]))
        begin = time.time()
        code, d, err = t.json("gps-check", stall, "--timeout-ms", "1000")
        took = (time.time() - begin) * 1000
        check_eq((code, d["status"]), (0, "timeout"), "timeout result")
        check(1000 <= d["ms"] < 3500 and took < 5000, f"timeout took {d['ms']} ms ({took:.0f} ms wall)")
        check_eq((d["errorElement"], d["message"].split(":")[0]), ("t", "A queue is missing"), "a timeout names what is stuck")
        begin = time.time()
        code, d, err = t.json("gps-check", "--timeout-ms", "700", stall)  # option first
        check_eq((code, d["status"]), (0, "timeout"), "option before file")
        check(700 <= d["ms"] < 3000, f"700 ms timeout took {d['ms']}")

        # ---- the GUI's Cancel: SIGTERM in the middle of a wait that would last 10 minutes. Gone soon, one JSON
        # line as always, no process and no temp file left behind.
        tmp = t.path("cancel-tmp")
        os.mkdir(tmp)
        for tool in ("gps-check", "gps-run"):
            p = subprocess.Popen([os.path.join(t.bin, tool), stall, "--timeout-ms", "600000"], stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, text=True, env=dict(os.environ, TMPDIR=tmp))
            time.sleep(1)
            check(p.poll() is None, f"{tool}: still waiting 1 s after the start")
            begin = time.time()
            p.send_signal(signal.SIGTERM)
            try:
                stdout, stderr = p.communicate(timeout=10)
            except subprocess.TimeoutExpired:
                p.kill()
                stdout, stderr = p.communicate()
                check(False, f"{tool}: SIGTERM did not end it within 10 s")
            took = time.time() - begin
            print(f"   {tool}: exit {took:.2f} s after SIGTERM")
            most = 2.0 if tool == "gps-check" else 5.0  # a run first waits whether what it writes gets on
            check(took < most, f"{tool}: exit {took:.2f} s after SIGTERM, want under {most} s")
            check(not os.path.exists(f"/proc/{p.pid}"), f"{tool}: no process left")
            check_eq(os.listdir(tmp), [], f"{tool}: no temp file left")
            lines = [l for l in stdout.split("\n") if l]
            check_eq(len(lines), 1, f"{tool}: one JSON line after SIGTERM")
            if lines:
                d = json.loads(lines[0])
                check_eq(d["status"], "error" if tool == "gps-check" else "interrupted", f"{tool}: status after SIGTERM")
                if tool == "gps-check":
                    check("asked to stop" in d["message"], f"{tool}: message says why: {d['message']}")

        # ---- a malformed file: still a result, exit 0
        for name, text in (("malformed.conf", "this is not a conf file\n"),
                           ("noheader.conf", "[element:a]\nfactory=videotestsrc\n"),
                           ("unclosed.conf", "[gstpipestudio\nversion=1\n"),
                           ("badlink.conf", "[gstpipestudio]\nversion=1\n[element:a]\nfactory=fakesink\n[link:0]\nsrc=a\nsrcpad=src\nsink=ghost\nsinkpad=sink\n"),
                           ("empty.conf", "")):
            code, d, err = t.json("gps-check", t.write(name, text))
            check_eq(code, 0, f"{name} exit")
            has_types(d, RESULT, name)
            check_eq(d["status"], "error", f"{name} status")
            check(name in d["message"], f"{name}: message names the file: {d['message']}")
            check_eq(d["pads"], [], f"{name}: no pads")
        code, d, err = t.json("gps-check", t.path("does-not-exist.conf"))
        check_eq((code, d["status"]), (2, "error"), "missing file")
        check("does-not-exist.conf" in d["message"], "missing file message")
        has_types(d, RESULT, "missing file")

        # ---- usage errors: exit 2
        for args in ([], ["a.conf", "b.conf"], [plan, "--timeout-ms"], [plan, "--timeout-ms", "abc"], [plan, "--timeout-ms", "0"],
                      [plan, "--timeout-ms", "-5"]):
            code, d, err = t.json("gps-check", *args)
            check_eq(code, 2, f"usage exit for {args}")
            check(d is not None and is_str(d.get("error")), f"usage JSON for {args}")
        # ---- GStreamer debug output stays on stderr
        code, d, err = t.json("gps-check", done, env={"GST_DEBUG": "4"})
        check_eq((code, d["status"]), (0, "ok"), "GST_DEBUG run")
        check(len(err) > 2000, "GST_DEBUG goes to stderr")
    finally:
        t.cleanup()
    return finish("cli_check_test")


sys.exit(main())
