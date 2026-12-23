"""gps-run: what v2 never tested (docs/v3/evidence/hydrogen-step1-test-inventory.md): the --timeout-ms range and
that a plugin printing to stdout cannot break the one JSON line."""
import json
import os
import subprocess
import sys
import tempfile

failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def run(exe, *args):
    p = subprocess.run([exe, *args], capture_output=True, text=True, errors="replace", timeout=60)
    return p.returncode, [l for l in p.stdout.split("\n") if l]


def main():
    exe = sys.argv[1]
    folder = tempfile.mkdtemp(prefix="gps-v3-cli-")
    plan = os.path.join(folder, "dump.conf")
    with open(plan, "w") as f:  # fakesink dump=true hexdumps every buffer to stdout
        f.write("[gstpipestudio]\nversion=1\n\n[element:v]\nfactory=videotestsrc\nprop.num-buffers=2\n\n"
                "[element:k]\nfactory=fakesink\nprop.dump=true\n\n[link:0]\nsrc=v\nsrcpad=src\nsink=k\nsinkpad=sink\n")

    for bad in ("0", "-5", "86400001", "x"):
        code, lines = run(exe, plan, "--timeout-ms", bad)
        check(code == 2, f"--timeout-ms {bad}: exit {code}")
        check(len(lines) == 1 and "error" in json.loads(lines[0]), f"--timeout-ms {bad}: stdout {lines[:2]}")

    code, lines = run(exe, plan)
    check(code == 0, f"dump plan exit {code}")
    check(len(lines) == 1, f"stdout holds {len(lines)} lines, want only the JSON one")
    check(lines and json.loads(lines[-1]).get("status") == "eos", f"dump plan result {lines[-1:]}")

    os.remove(plan)
    os.rmdir(folder)
    print("cli_extra_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
