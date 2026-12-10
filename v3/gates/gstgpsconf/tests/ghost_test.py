#!/usr/bin/env python3
"""A .conf whose input is open is a filter: its free Always sink pad is a pad of the element (new in v3)."""
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(sys.argv[3], "tests", "cli"))
from clitest import check, check_eq, conf, finish  # noqa: E402

FRAME = 384  # 16x16 I420
CAPS = "video/x-raw,format=I420,width=16,height=16"

tmp = tempfile.mkdtemp(prefix="gps-ghost-")
try:
    media = os.path.join(tmp, "media")
    subprocess.run([sys.argv[2], media], check=True, capture_output=True)
    confs = os.path.join(tmp, "confs")
    os.mkdir(confs)
    env = dict(os.environ, GST_REGISTRY=os.path.join(tmp, "registry.bin"), GST_PLUGIN_PATH=sys.argv[1], GPS_PIPELINE_PATH=confs)

    def run(*args):
        p = subprocess.run(args, capture_output=True, text=True, errors="replace", env=env, timeout=120)
        return p.returncode, p.stdout, p.stderr

    def write(name, text):
        with open(os.path.join(confs, name + ".conf"), "w") as f:
            f.write(text)

    write("filter", conf([("a", "identity", {}), ("b", "identity", {})], [("a", "src", "b", "sink")]))
    # dec's src pad comes later: conv.sink waits for it and is not free; mix's sink_%u is asked for, never free
    write("decode", conf([("dec", "decodebin", {}), ("conv", "audioconvert", {}), ("mix", "audiomixer", {}), ("enc", "wavenc", {})],
                         [("dec", "src_%u#0", "conv", "sink"), ("conv", "src", "mix", "sink_%u"), ("mix", "src", "enc", "sink")]))

    code, out, err = run("gst-inspect-1.0", "filter")
    pads = out[out.find("\nPads:"):out.find("\nElement Properties:")]
    check("SINK: 'a_sink'" in pads and "SRC: 'b_src'" in pads, f"both open ends are pads: {pads!r}")
    check("a_src" not in pads and "b_sink" not in pads, f"linked pads are not: {pads!r}")
    raw = os.path.join(tmp, "out.raw")
    code, out, err = run("gst-launch-1.0", "-q", "videotestsrc", "num-buffers=3", "!", CAPS, "!", "filter", "!", "filesink", f"location={raw}")
    check_eq((code, os.path.getsize(raw) if os.path.exists(raw) else -1), (0, 3 * FRAME), f"the conf is a filter: {err[-300:]}")

    code, out, err = run("gst-inspect-1.0", "decode")
    pads = out[out.find("\nPads:"):out.find("\nElement Properties:")]
    check("SINK: 'dec_sink'" in pads, f"decodebin's sink is open: {pads!r}")
    check("conv_sink" not in pads and "mix_sink" not in pads, f"a sink whose link is still to come is not: {pads!r}")
    wav = os.path.join(tmp, "in.wav")
    code, out, err = run("gst-launch-1.0", "-q", "audiotestsrc", "num-buffers=5", "!", "wavenc", "!", "filesink", f"location={wav}")
    out2 = os.path.join(tmp, "out.wav")
    code, out, err = run("gst-launch-1.0", "-q", "filesrc", f"location={wav}", "!", "decode", "!", "filesink", f"location={out2}")
    check(code == 0 and os.path.exists(out2) and os.path.getsize(out2) > 1000, f"decoded through the conf: {code} {err[-300:]}")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(finish("ghost_test"))
