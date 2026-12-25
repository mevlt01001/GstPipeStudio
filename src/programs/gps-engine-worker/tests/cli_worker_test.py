"""gps-engine-worker: it answers one line with one line, and ends when the program that asks is gone, also when GStreamer hangs."""
import json
import os
import subprocess
import sys
import time

from clitest import *


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    worker = [os.path.join(sys.argv[1], "gps-engine-worker")]
    try:
        p = subprocess.run(worker, input='{"op":"version"}\nnonsense\n', capture_output=True, text=True, timeout=60)
        answers = [json.loads(line) for line in p.stdout.splitlines()]
        check_eq((p.returncode, [sorted(a)[0] for a in answers]), (0, ["result", "error"]), "one answer a line")

        # ---- it ends well when it is not asked any more, each time
        ended = {}
        for _ in range(60):
            with subprocess.Popen(worker, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as p:
                p.stdin.write(b'{"op":"version"}\n')
                p.stdin.flush()
                p.stdout.readline()
                p.stdin.close()
                p.wait(timeout=20)
            ended[p.returncode] = ended.get(p.returncode, 0) + 1
        check_eq(ended, {0: 60}, "how 60 workers ended")

        # ---- a long answer to one who asks no more and reads slowly
        with subprocess.Popen(worker, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as p:
            p.stdin.write(b'{"op":"factories"}\n')
            p.stdin.close()
            time.sleep(8.5)
            answer = p.stdout.read()
        check(len(answer) > 100_000 and answer.endswith(b"\n"), f"the whole answer: {len(answer)} bytes")

        # ---- an element that waits for a file nobody writes; whoever asked is gone
        fifo = t.path("fifo")
        os.mkfifo(fifo)
        asked = {"op": "import", "text": f"filesrc location={fifo} ! decodebin ! fakesink", "timeoutMs": 10000}
        with subprocess.Popen(worker, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as p:
            p.stdin.write((json.dumps(asked) + "\n").encode())
            p.stdin.flush()
            time.sleep(1)
            check(p.poll() is None, "it waits for the file")
            p.stdin.close()
            began = time.monotonic()
            try:
                p.wait(timeout=15)
            except subprocess.TimeoutExpired:
                p.kill()
                check(False, "a worker that hangs ends after the one that asked")
            took = time.monotonic() - began
            check(took > 1, f"it hung, or this shows nothing: {took:.1f} s")
    finally:
        t.cleanup()
    return finish("cli_worker_test")


sys.exit(main())
