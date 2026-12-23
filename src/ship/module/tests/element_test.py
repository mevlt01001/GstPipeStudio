#!/usr/bin/env python3
"""A package is a GStreamer element too. argv: the test packages' folder, the repository."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(sys.argv[2], "tests", "cli"))
from clitest import check, check_eq, finish  # noqa: E402

packages = sys.argv[1]
tmp = tempfile.mkdtemp(prefix="gps-ship-")
FRAME = 384  # 16x16 I420
CAPS = "video/x-raw,format=I420,width=16,height=16"


def run(*args, path=packages, registry="registry.bin"):
    env = dict(os.environ, GST_REGISTRY=os.path.join(tmp, registry), GST_PLUGIN_PATH=path)
    p = subprocess.run(args, capture_output=True, text=True, errors="replace", env=env, timeout=40)
    return p.returncode, p.stdout, p.stderr


try:
    code, out, err = run("gst-inspect-1.0", "gpspkgrun")
    check_eq(code, 0, f"gst-inspect: {err[-300:]}")
    check(re.search(r"Description\s+A test package", out), "its description")
    check(re.search(r"Klass\s+Generic/Bin", out) and re.search(r"Author\s+GstPipeStudio", out), "a bin of ours")
    check(re.search(r"Version\s+0\.2\.0", out), f"its version: {out[:600]}")
    check(re.search(r"frames\s+: v\.num-buffers.*\n.*\n\s+Integer\. Range: -1 - 2147483647", out), "a parameter typed like its target")
    check("GpsBin_gpspkgrun" in out, "its own GType name")
    code, out, err = run("gst-launch-1.0", "-q", "gpspkgrun", "frames=2")
    check_eq(code, 0, f"gst-launch: {err[-300:]}")

    code, out, err = run("gst-inspect-1.0", "gpspkgfilter")
    templates = out[out.find("Pad Templates:"):out.find("Element has no clocking")]
    check(re.search(r"SINK template: 'id_sink'\s+Availability: Always\s+Capabilities:\s+ANY", templates), f"sink template: {templates}")
    check(re.search(r"SRC template: 'id_src'\s+Availability: Always\s+Capabilities:\s+video/x-raw", templates), f"src template: {templates}")
    pads = out[out.find("\nPads:"):out.find("\nElement Properties:")]
    check(re.search(r"SINK: 'id_sink'\s+Pad Template: 'id_sink'", pads) and re.search(r"SRC: 'id_src'\s+Pad Template: 'id_src'", pads), f"pads: {pads!r}")
    raw = os.path.join(tmp, "out.raw")
    code, out, err = run("gst-launch-1.0", "-q", "videotestsrc", "num-buffers=3", "!", CAPS, "!", "gpspkgfilter", "!", "filesink", f"location={raw}")
    check_eq((code, os.path.getsize(raw) if os.path.exists(raw) else -1), (0, 3 * FRAME), f"a filter: {err[-300:]}")

    code, out, err = run("gst-launch-1.0", "-q", "gpspkgmissing")
    check(code != 0 and "no_such_factory" in err, f"what cannot be built says why: {err[-300:]}")

    code, out, err = run("gst-inspect-1.0", "gpspkgbundled")
    check(re.search(r"care\s+: p\.qos.*\n.*\n\s+Boolean", out), f"its own plugin's parameter is typed: {out[-900:]}{err[-300:]}")

    # alone, with no plugin path: the plugins folder beside it is enough. It is loaded while GStreamer holds the lock
    # of its loader, so its parameters are plain strings; it must not hang.
    alone = "--gst-plugin-load=" + os.path.join(packages, "libgpspkgbundled.so")
    code, out, err = run("gst-inspect-1.0", alone, "gpspkgbundled", path="", registry="alone.bin")
    check(re.search(r"care\s+: p\.qos.*\n.*\n\s+String", out), f"its parameter is there: {out[-900:]}{err[-300:]}")
    code, out, err = run("gst-launch-1.0", "-q", alone, "gpspkgbundled", "care=true", path="", registry="alone.bin")
    check_eq(code, 0, f"plays with its own plugin: {err[-300:]}")

    # the same, with the parameter's element known to the registry but not loaded yet
    code, out, err = run("gst-inspect-1.0", "--gst-plugin-load=" + os.path.join(packages, "libgpspkgrun.so"), "gpspkgrun", path="", registry="alone.bin")
    check(code == 0 and re.search(r"frames\s+: v\.num-buffers", out), f"does not hang: {err[-300:]}")

    out = subprocess.run(["nm", "-D", "--defined-only", os.path.join(packages, "libgpspkgrun.so")], capture_output=True, text=True).stdout
    check_eq(sorted(line.split()[-1] for line in out.splitlines()), ["gps_pipeline_get_module_v1", "gst_plugin_gpspkgrun_get_desc"], "all it exports")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(finish("element_test"))
