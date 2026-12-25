"""gps-import, gps-run: what goes into a multiqueue's sink_1 comes out of its src_1, in whatever order the command writes them
and with or without a probe. Each decoder takes one format only, so a swapped branch does not play."""
import itertools
import os
import sys
from concurrent.futures import ThreadPoolExecutor

from clitest import *

# What a branch gives, and what alone can read it.
BRANCHES = {
    "jpeg": ("videotestsrc num-buffers=3 ! jpegenc", "jpegdec"),
    "png": ("videotestsrc num-buffers=3 ! pngenc", "pngdec"),
    "alaw": ("audiotestsrc num-buffers=3 ! alawenc", "alawdec"),
}


def crossed():
    """Three branches: their sinks written in every order, their outputs in another."""
    kinds = list(BRANCHES)
    for numbers in itertools.permutations([0, 1, 2]):
        into = " ".join(f"{BRANCHES[k][0]} ! q.sink_{n}" for k, n in zip(kinds, numbers))
        out = " ".join(f"q.src_{n} ! {BRANCHES[k][1]} ! fakesink" for k, n in reversed(list(zip(kinds, numbers))))
        yield f"multiqueue name=q {into} {out}"


def film_commands(film):
    """The film's sound comes first."""
    read = f"filesrc location={film} ! qtdemux name=d multiqueue name=q "
    both = "q.src_0 ! jpegdec ! fakesink q.src_1 ! alawdec ! fakesink"
    yield read + "d.video_0 ! q.sink_0 d.audio_0 ! q.sink_1 " + both
    yield read + "d.audio_0 ! q.sink_1 d.video_0 ! q.sink_0 " + both
    yield read + "d.video_0 ! jpegparse ! q.sink_0 d.audio_0 ! q.sink_1 " + both
    yield read + "d.audio_0 ! q.sink_1 d.video_0 ! jpegparse ! q.sink_0 " + both
    yield read + "d.video_0 ! image/jpeg ! q.sink_0 d.audio_0 ! audio/x-alaw ! q.sink_1 " + both
    # GStreamer makes the second link behind q before the film is read, not the first
    yield read + ("multiqueue name=r d.video_0 ! q.sink_0 d.audio_0 ! audio/x-alaw ! q.sink_1 "
                  "q.src_0 ! r.sink_0 r.src_0 ! jpegdec ! fakesink q.src_1 ! r.sink_1 r.src_1 ! alawdec ! fakesink")
    # not said which pad, but which format
    yield read + ("d. ! image/jpeg ! q. audiotestsrc num-buffers=3 ! q. "
                  "q. ! jpegdec ! fakesink q. ! audioconvert ! fakesink")


def broadcast_commands(ts):
    """Two sounds, each asked for by its own name: one channel in the first, two in the second."""
    read = f"filesrc location={ts} ! tsdemux name=d multiqueue name=q "
    both = "q.src_0 ! audio/x-opus,channels=1 ! fakesink q.src_1 ! audio/x-opus,channels=2 ! fakesink"
    yield read + "d.audio_0_0041 ! q.sink_0 d.audio_0_0042 ! q.sink_1 " + both
    yield read + "d.audio_0_0042 ! q.sink_1 d.audio_0_0041 ! q.sink_0 " + both
    yield read + ("videotestsrc num-buffers=3 ! q.sink_2 q.src_2 ! videoconvert ! fakesink "
                  "d.audio_0_0042 ! q.sink_1 d.audio_0_0041 ! q.sink_0 ") + both


OTHERS = [
    # numbers with a gap
    "multiqueue name=q audiotestsrc num-buffers=3 ! q.sink_7 videotestsrc num-buffers=3 ! q.sink_3 "
    "q.src_3 ! videoconvert ! fakesink q.src_7 ! audioconvert ! fakesink",
    # one multiqueue behind another
    "videotestsrc num-buffers=3 ! multiqueue name=q ! multiqueue name=r ! videoconvert ! fakesink "
    "audiotestsrc num-buffers=3 ! r. r. ! audioconvert ! fakesink",
    # a tee beside a source
    "multiqueue name=q videotestsrc num-buffers=3 ! tee name=t audiotestsrc num-buffers=3 ! q.sink_1 t. ! q.sink_0 "
    "t. ! queue ! fakesink q.src_0 ! videoconvert ! fakesink q.src_1 ! audioconvert ! fakesink",
    "multiqueue name=q videotestsrc num-buffers=3 ! tee name=t t. ! q.sink_0 audiotestsrc num-buffers=3 ! q.sink_1 "
    "t. ! queue ! fakesink q.src_0 ! videoconvert ! fakesink q.src_1 ! audioconvert ! fakesink",
    # formats on the way in
    "multiqueue name=q videotestsrc num-buffers=3 ! tee name=t t. ! video/x-raw,width=320 ! q.sink_0 "
    "audiotestsrc num-buffers=3 ! audio/x-raw,channels=1 ! q.sink_1 t. ! queue ! fakesink "
    "q.src_0 ! videoconvert ! fakesink q.src_1 ! audioconvert ! fakesink",
    # the source that stands first is linked last
    "multiqueue name=q videotestsrc num-buffers=3 name=v audiotestsrc num-buffers=3 ! q.sink_1 v. ! q.sink_0 "
    "q.src_0 ! videoconvert ! fakesink q.src_1 ! audioconvert ! fakesink",
]


def main():
    t = Tools(sys.argv[1], sys.argv[2])
    try:
        film = t.path("film.mov")
        code, _, err = t.run("gps-import", "--output", t.path("make.conf"),
                             f"qtmux name=m ! filesink location={film} audiotestsrc num-buffers=20 ! alawenc ! m.audio_0 "
                             "videotestsrc num-buffers=10 ! jpegenc ! m.video_0")
        check_eq(code, 0, "the film's command: " + err)
        code, _, err = t.run("gps-run", t.path("make.conf"), "--timeout-ms", "20000")
        check_eq(code, 0, "the film: " + err)

        ts = t.path("two.ts")
        code, _, err = t.run("gps-import", "--output", t.path("make_ts.conf"),
                             f"mpegtsmux name=m ! filesink location={ts} "
                             "audiotestsrc num-buffers=30 ! audio/x-raw,channels=1 ! opusenc ! m. "
                             "audiotestsrc num-buffers=30 ! audio/x-raw,channels=2 ! opusenc ! m.")
        check_eq(code, 0, "the broadcast's command: " + err)
        code, _, err = t.run("gps-run", t.path("make_ts.conf"), "--timeout-ms", "20000")
        check_eq(code, 0, "the broadcast: " + err)

        def play(number_and_case):
            number, (command, probe_ms) = number_and_case
            conf = t.path(f"{number}.conf")
            code, out, _ = t.run("gps-import", "--output", conf, "--probe-ms", probe_ms, command)
            if code == 0:
                code, out, _ = t.run("gps-run", conf, "--timeout-ms", "20000", "--json")
            return code, out, command, probe_ms

        commands = [*crossed(), *film_commands(film), *broadcast_commands(ts), *OTHERS]
        with ThreadPoolExecutor(4) as pool:
            for code, out, command, probe_ms in pool.map(play, enumerate(itertools.product(commands, ["0", "1000"]))):
                check(code == 0 and '"eos"' in out, f"--probe-ms {probe_ms} {command}: {code} {out.strip()[-300:]}")
    finally:
        t.cleanup()
    return finish("cli_import_pairs_test")


sys.exit(main())
