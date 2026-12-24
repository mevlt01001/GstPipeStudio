"""gps-mcp: what a client meets first: the tools, their answers and their refusals; and the program's own options.   cli_mcp_test.py <bin folder>"""
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile

import mcp
from mcp import Mcp, check


def main():
    bin, folder = sys.argv[1], tempfile.mkdtemp(prefix="gps-mcp-")
    try:
        audit = os.path.join(folder, "audit")
        os.makedirs(audit)
        m = Mcp(bin, folder, "--headless", "--audit-dir", audit)
        hello = m.ask("initialize", {"protocolVersion": "2025-03-26", "clientInfo": {"name": "cli_mcp_test", "version": "1.0"}, "capabilities": {}})
        check(hello["serverInfo"]["name"] == "gps-mcp" and hello["protocolVersion"] == "2025-03-26" and "instructions" in hello, "initialize")
        m.send("notifications/initialized")  # no answer
        names = [t["name"] for t in m.ask("tools/list")["tools"]]
        for name in ("get_studio_manual", "get_pipeline_state", "edit_pipeline", "validate_pipeline", "probe_pipeline_metrics", "search_elements",
                     "inspect_element", "inspect_media", "list_custom_plugins", "scaffold_custom_plugin", "get_custom_plugin_code", "update_custom_plugin_code",
                     "build_custom_plugin", "export_pipeline_so", "generate_host_integration_prompt", "open_pipeline", "save_pipeline"):
            check(name in names, f"tools/list has {name}")

        ok, manual = m.call("get_studio_manual")
        check(ok and "## 3. The loop" in manual and "validate (`validate_pipeline`)" in manual, "the manual explains the loop")
        check(all(f"`{op}`" in manual for op in ("clear", "add_element", "remove_element", "set_property", "connect", "disconnect", "set_link_caps",
              "expose_param", "add_gst_launch", "auto_align")), "the manual names every operation")

        edited = m.edit({"op": "add_element", "id": "src", "factory": "videotestsrc", "props": {"num-buffers": 3}},
                        {"op": "add_element", "id": "sink", "factory": "fakesink"},
                        {"op": "connect", "src": "src", "srcPad": "src", "sink": "sink", "sinkPad": "sink"})
        check(len(edited["graph"]["elements"]) == 2 and len(edited["graph"]["links"]) == 1, f"edit_pipeline: {edited}")
        check(m.tool("validate_pipeline")["status"] == "ok", "validate_pipeline")
        code, rest, _ = m.end()
        check(code == 0 and not rest, "a clean end")

        path = os.path.join(audit, "mcp_audit.jsonl")
        with open(path) as f:
            entries = [json.loads(line) for line in f]
        check([(e["method"], e["toolOrResource"]) for e in entries] == [("initialize", ""), ("tools/call", "get_studio_manual"),
              ("tools/call", "edit_pipeline"), ("tools/call", "validate_pipeline")], "what is recorded")
        check(all(e["requestJson"] and e["responseJson"] and e["clientName"] == "cli_mcp_test" and e["ok"] is True for e in entries), "each record")
        check([e["seq"] for e in entries] == [1, 2, 3, 4] and stat.S_IMODE(os.stat(path).st_mode) == 0o600, "its numbers, its mode")
        check(os.listdir(audit) == ["mcp_audit.jsonl"] and not os.path.exists(os.path.join(folder, "user")), "and nowhere else")

        check([e["told"] for e in entries] == ["", "", "added fakesink_1, videotestsrc_0", "checked the pipeline: it works"], f"in words: {[e['told'] for e in entries]}")
        p = subprocess.run([os.path.join(bin, "gps-mcp"), "--activity", "--audit-dir", audit], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=30)
        lines = p.stdout.splitlines()
        check(p.returncode == 0 and len(lines) == 2 and lines[0].endswith("cli_mcp_test   checked the pipeline: it works") and
              lines[1].endswith("added fakesink_1, videotestsrc_0"), f"--activity: {p.stdout}")
        p = subprocess.run([os.path.join(bin, "gps-mcp"), "--activity", "--audit-dir", folder + "/none"], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=30)
        check(p.returncode == 0 and p.stdout == "No AI client has done anything here yet.\n" and not os.path.exists(folder + "/none"), "nothing done yet")

        # without --audit-dir: in the user's folder, which is not there yet; =value; the variable
        for options, env, where in (([], {}, "user/state/mcp"), (["--audit-dir=" + folder + "/two"], {}, "two"), ([], {"GPS_MCP_AUDIT_DIR": folder + "/three"}, "three")):
            subprocess.run([os.path.join(bin, "gps-mcp"), *options], input='{"id":1,"method":"initialize"}\n', text=True, capture_output=True, timeout=30,
                           env={**os.environ, "GPS_USER_DIR": folder + "/user", "HOME": folder, **env})
            check(os.path.isfile(os.path.join(folder, where, "mcp_audit.jsonl")), f"recorded in {where}")

        # one that cannot be written: said once, and the answers come
        p = subprocess.run([os.path.join(bin, "gps-mcp"), "--audit-dir", "/proc/none"], input='{"id":1,"method":"initialize"}\n' * 2, text=True,
                           capture_output=True, timeout=30, env={**os.environ, "GPS_USER_DIR": folder + "/user"})
        check(len(p.stdout.splitlines()) == 2 and p.stderr.count("the audit log is not kept: cannot make /proc/none") == 1, f"no log: {p.stderr}")

        run = lambda *args: subprocess.run([os.path.join(bin, "gps-mcp"), *args], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=30)
        for option in ("--help", "-h"):
            p = run(option)
            check(p.returncode == 0 and "--audit-dir" in p.stdout and not p.stderr, option)
        for wrong in (["--what"], ["word"], ["--audit-dir"], ["--install-client", "nobody"], ["--client-status=yes", "x"]):
            p = run(*wrong)
            check(p.returncode == 2 and not p.stdout and "--audit-dir" in p.stderr, f"{wrong}")

        # 8. AI clients, in a home folder of this test
        home = os.path.join(folder, "home")
        for_clients = lambda *args: run(*args, "--home", home)
        said = lambda p: json.loads(p.stdout) if p.returncode == 0 else check(False, f"{p.args}: {p.returncode} {p.stderr}") or {}
        check(said(for_clients("--install-client", "all")) == {"ok": True, "installed": [], "skipped": ["antigravity", "claude-desktop", "claude-code", "codex"]}, "none is here")
        for id in ("codex", "antigravity"):
            check(said(for_clients("--install-client", id)) == {"ok": True, "installed": [id], "skipped": []}, f"install {id}")
        here = {c["id"]: c for c in said(for_clients("--client-status"))["clients"]}
        check([(id, c["detected"], c["installed"]) for id, c in here.items()] == [("antigravity", True, True), ("claude-desktop", False, False),
              ("claude-code", False, False), ("codex", True, True)], f"status: {here}")
        program = os.path.join(os.path.realpath(bin), "gps-mcp")
        check([c["command"] for c in here.values()] == [program, "", "", program], f"which program: {here}")
        config = os.path.join(home, ".gemini/config/mcp_config.json")
        check(here["antigravity"]["configPath"] == config, "its file")
        with open(config) as f:
            check(json.load(f) == {"mcpServers": {"gstpipestudio": {"command": os.path.join(os.path.realpath(bin), "gps-mcp")}}}, "the program, with its full path")
        skill = os.path.join(home, ".agents/skills/gstpipestudio-pipeline-architect/SKILL.md")
        check(os.path.isfile(skill), "codex's skills")
        check(said(for_clients("--uninstall-client=codex")) == {"ok": True, "removed": ["codex"]}, "uninstall")
        check(not os.path.exists(os.path.dirname(skill)), "its skills are gone")
        check(said(for_clients("--uninstall-client", "all")) == {"ok": True, "removed": ["antigravity"]}, "uninstall all")
        said(for_clients("--install-client=claude-desktop", "--command=/x/gps-mcp"))
        with open(os.path.join(home, ".config/Claude/claude_desktop_config.json")) as f:
            check("/x/gps-mcp" in f.read(), "another program")
        with open(os.path.join(home, ".claude.json"), "w") as f:
            f.write("{broken")
        p = for_clients("--install-client", "claude-code")
        check(p.returncode == 1 and not p.stdout and "claude-code: " in p.stderr and "left as it is" in p.stderr, f"a broken file: {p.stderr}")
    finally:
        shutil.rmtree(folder)
    sys.exit(mcp.finish("cli_mcp_test"))


if __name__ == "__main__":
    main()
