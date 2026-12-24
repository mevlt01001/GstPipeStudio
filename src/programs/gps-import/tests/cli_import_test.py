"""gps-import: JSON schema and launch normalization CLI smoke test."""
import sys
from clitest import *

def main():
    t = Tools(sys.argv[1], sys.argv[2])
    try:
        out = t.path("imported.conf")
        code, d, err = t.json("gps-import", "--output", out, "--probe-ms", "500",
                              "videotestsrc num-buffers=2 ! video/x-raw,width=16,height=16 ! fakesink")
        check_eq(code, 0, "import exit")
        check_eq(d["status"], "ok", "import status")
        check_eq(d["elements"], 2, "collapsed capsfilter onto link")
        check_eq(d["links"], 1, "one link")

        # What is not installed: the pipeline is there to see, with what brings it.
        code, d, err = t.json("gps-import", "--output", out, "videotestsrc ! no_such_element_xyz ! fakesnk")
        check_eq((code, d["status"], d["reader"]), (0, "ok", "text"), "read from the text")
        check_eq([(a["element"], a["similar"]) for a in d["notInstalled"]], [("no_such_element_xyz", ""), ("fakesnk", "fakesink")],
                 "every element that is not installed")

        # Two that cannot be linked: there to see too, and the check names the place.
        code, d, err = t.json("gps-import", "--output", out, "videotestsrc num-buffers=2 ! jpegdec ! fakesink")
        check_eq((code, d["reader"], d["links"]), (0, "text", 2), "a link GStreamer refuses")
        check("could not link" in d["warnings"][0], f"it says so: {d}")
        code, d, err = t.json("gps-check", out)
        check(d["status"] == "error" and d["refused"], f"the check names the link: {d}")

        # A link that was sent: what it holds, as a file.
        code, d, err = t.json("gps-import", "--output", out,
                              "https://mevlt01001.github.io/GstPipeStudio/view/#p=AbcAAK2zAQAwgrMBADCNTgEAMI5OAalvAYNGAI2_AIXXAIi3AA")
        check_eq((code, d["reader"], d["elements"], d["links"]), (0, "link", 2, 1), "read from a link")
        code, d, err = t.json("gps-import", "--output", out, "https://mevlt01001.github.io/GstPipeStudio/view/#p=AbcAAK2z")
        check(code == 1 and "not whole" in d["message"], f"a link cut short: {d}")

        # Invalid launch description returns non-zero with error status.
        code, d, err = t.json("gps-import", "--output", out, "videotestsrc ! ! fakesink")
        check(code != 0, "bad import exits non-zero")
        check_eq(d["status"], "error", "bad import status")
        check("missing between two !" in d["message"], "it says what is wrong: " + d["message"])
    finally:
        t.cleanup()
    return finish("cli_import_test")


sys.exit(main())
