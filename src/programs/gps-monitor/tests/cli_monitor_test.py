"""gps-monitor: a line for each sample and one for how it ended; a table for a person."""
import json
import re
import socket
import sys
from clitest import *

def main():
    t = Tools(sys.argv[1], sys.argv[2])
    try:
        plan = t.write("mon.conf", conf([("src", "videotestsrc", {"num-buffers": 5}), ("out", "fakesink", {})],
                                        [("src", "src", "out", "sink", "video/x-raw,width=16,height=16")]))
        code, out, err = t.run("gps-monitor", plan)
        check_eq(code, 0, "monitor exit")
        lines = [json.loads(line) for line in out.strip().splitlines() if line.strip()]
        check(len(lines) >= 1, "at least final RunResult printed")
        check_eq(lines[-1]["status"], "eos", "final status eos")

        # ---- a person at a terminal sees a table, drawn anew in its place
        plan = t.write("slow.conf", conf(
            [("v", "videotestsrc", {"is-live": "true"}), ("q", "queue", {"leaky": "downstream", "max-size-buffers": 2}),
             ("slow", "identity", {"sleep-time": 80000}), ("k", "fakesink", {"sync": "false"})],
            [("v", "src", "q", "sink"), ("q", "src", "slow", "sink"), ("slow", "src", "k", "sink")]))
        code, seen = t.at_terminal("gps-monitor", plan, "--timeout-ms", "2600", rows=20, columns=100)
        check(code == 0 and seen.endswith(", when its time was up.\n"), f"how it ended: {code} {seen[-200:]!r}")
        tables = re.split(r"\x1b\[\d+A\r", seen)  # each over the one before
        check(4 <= len(tables) <= 6 and seen.count("Ctrl+C ends it.") == len(tables) - 1, f"about one a second: {len(tables)}")
        lines = tables[-1].replace("\x1b[K", "").split("\n")
        title, rows = re.split(r"\s{2,}", lines[2].strip()), {l.split()[0]: l.split()[1:] for l in lines[4:8]}
        check_eq(list(rows), ["v", "q", "slow", "k"], "a row an element")
        check_eq(title, ["In", "Out", "Works for", "Waits for", "Lost", "Late by"], "the numbers' names")
        check(len({len(l) for l in lines[2:8]}) == 1 and len(lines[2]) <= 80, f"columns below each other: {lines[2:8]}")
        check(70 < float(rows["slow"][2]) < 100 and rows["q"][2] == "—", f"who is slow: {rows}")
        check(float(rows["q"][4]) > 10 and rows["slow"][4] == "—", f"where pictures are lost: {rows}")
        check("\nslow cannot keep up: it needs 80 ms for each picture, so at most 12 a second get through." in tables[-1].replace("\x1b[K", ""),
              f"and why it is slow: {tables[-1]!r}")
        # Where there is little room the sentences are wrapped, the table's rows are cut, and what is drawn next goes over all of it.
        code, seen = t.at_terminal("gps-monitor", plan, "--timeout-ms", "2600", rows=14, columns=50)
        drawn = [part.replace("\x1b[K", "").split("\n")[:-1] for part in seen.split("\x1b[J")[:-1]]
        ups = [int(n) for n in re.findall(r"\x1b\[(\d+)A\r", seen)]
        check_eq(ups, [len(lines) for lines in drawn[:-1]], "it goes up by what it drew")
        last = [re.sub(r"\x1b\[\d+A\r", "", l) for l in drawn[-1]]
        check(all(len(l) <= 50 for l in last) and len(last) == 13, f"in the room there is: {last}")
        check("slow cannot keep up: it needs 80 ms for each picture, so at most 12 a second get through." in " ".join(last), f"wrapped: {last}")
        check(any(re.fullmatch(r"… \d more rows, \d more columns?: enlarge the window", l) for l in last), f"the table gives way: {last}")
        heads = re.split(r"\s{2,}", next(l for l in last if l.strip().startswith("In")).strip())
        check(heads == title[:len(heads)] and len(heads) < len(title), f"whole columns only: {heads}")
        code, seen = t.at_terminal("gps-monitor", plan, "--timeout-ms", "900", rows=4, columns=20)
        check(code == 0 and "\x1b[3A\r" in seen, f"a tiny window: {seen!r}")
        # ---- branches without a queue: not one picture, so nobody says that it keeps up, but what a check says
        stuck = t.write("stuck.conf", conf([("v", "videotestsrc", {}), ("t", "tee", {}, {"src_%u": 2}), ("a", "fakesink", {}), ("b", "fakesink", {})],
                                           [("v", "src", "t", "sink"), ("t", "src_%u#0", "a", "sink"), ("t", "src_%u#1", "b", "sink")]))
        why = "A queue is missing: the branches after t wait for each other. Put a queue at the beginning of each."
        code, out, err = t.run("gps-monitor", stuck, "--timeout-ms", "6500")
        last = json.loads(out.strip().splitlines()[-1])
        check(code == 0 and last["message"] == why and last["explanation"]["what"] == why, f"why nothing moves: {code} {last}")
        check("It keeps up" not in out and '"silence":{"element":"t"' in out, "and never that it keeps up")
        code, seen = t.at_terminal("gps-run", stuck, stop_at="at the beginning of each.")
        check(code == 1 and seen.count(why) == 2 and "✗ Stopped after" in seen, f"gps-run tells while it waits, and at the end: {seen!r}")

        # ---- a camera that takes the call and says nothing: that is told, and not that its output never came
        with socket.create_server(("127.0.0.1", 0)) as camera:
            silent = t.write("silent.conf", conf(
                [("cam", "rtspsrc", {"location": f"rtsp://127.0.0.1:{camera.getsockname()[1]}/s"}), ("d", "rtph264depay", {}), ("k", "fakesink", {})],
                [("cam", "stream_%u#0", "d", "sink"), ("d", "src", "k", "sink")]))
            code, out, err = t.run("gps-monitor", silent, "--timeout-ms", "5700")
        last = json.loads(out.strip().splitlines()[-1])
        check(last["message"].startswith("Nothing came from cam in ") and last["message"].endswith("Is the camera on, and is its address right?"),
              f"a silent camera: {last}")

        code, seen = t.at_terminal("gps-monitor", "--json", plan, "--timeout-ms", "600", log=t.path("log.txt"))
        check(code == 0 and all(json.loads(l) for l in seen.split("\n") if l), "--json on a terminal")
    finally:
        t.cleanup()
    return finish("cli_monitor_test")


sys.exit(main())
