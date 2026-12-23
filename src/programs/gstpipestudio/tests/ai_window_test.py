"""gps-mcp drives the open window: both programs as they are, on a screen that is not there.   ai_window_test.py <bin folder>"""
import glob
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "../../gps-mcp/tests"))
import mcp  # noqa: E402
from mcp import Mcp, check  # noqa: E402


def wait(what, seconds=20):
    end = time.monotonic() + seconds
    while not what() and time.monotonic() < end:
        time.sleep(0.05)
    return bool(what())


def main(bin):
    with tempfile.TemporaryDirectory(prefix="gps-ai-") as folder:
        m = Mcp(bin, folder)
        socket = os.path.join(folder, "user/state/window.sock")
        studio = subprocess.Popen([os.path.join(bin, "gstpipestudio")], env={**m.env, "QT_QPA_PLATFORM": "offscreen"},
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            print("-- the window opens: what it shows is worked on")
            check(wait(lambda: os.path.exists(socket)), "the window lets AI clients in")
            m.ask("initialize", {"clientInfo": {"name": "a-test"}, "protocolVersion": "2025-06-18"})
            check("window" in m.tool("get_pipeline_state")["where"], "where")
            for i in range(3):  # one right after the other
                m.edit({"op": "add_element", "factory": "videotestsrc", "id": "a"}, {"op": "add_element", "factory": "fakesink", "id": "b"},
                       {"op": "connect", "src": "a", "sink": "b"})
            check(m.tool("validate_pipeline")["complete"], "validated here")
            backups = os.path.join(folder, "user/state/backups/*.conf")
            check(wait(lambda: any(open(p).read().count("[element:") == 6 for p in glob.glob(backups))), "the window has it: its backup")
            file = os.path.join(folder, "a.conf")
            check(m.tool("save_pipeline", path=file)["path"] == file, "saved by the window")
            check(not m.tool("get_pipeline_state")["modified"] and open(file).read().count("[element:") == 6, "all of it")
        finally:
            studio.kill()
            studio.wait()
        print("-- the window is gone")
        check("closed" in m.no("edit_pipeline", operations=[{"op": "clear"}]), "it is told")
        check("your own" in m.tool("get_pipeline_state")["where"], "its own again")
        m.end()
    return mcp.finish("ai_window_test")


sys.exit(main(sys.argv[1]))
