"""A client of gps-mcp for its tests: starts it in a user folder of its own, asks, hears."""
import json
import os
import subprocess

checks = failures = 0


def check(condition, text):
    global checks, failures
    checks += 1
    if not condition:
        failures += 1
        print(f"FAIL {text}")


def finish(name):
    print(f"{name}: {checks} checks, {failures} failures")
    return 1 if failures else 0


class Mcp:
    def __init__(self, bin, folder, *options):
        self.env = {**os.environ, "GPS_USER_DIR": os.path.join(folder, "user"), "HOME": folder}
        for name in ("GPS_MCP_AUDIT_DIR", "GPS_TEMPLATE_PATH"):
            self.env.pop(name, None)
        self.process = subprocess.Popen([os.path.join(bin, "gps-mcp"), *options], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True, env=self.env)
        self.last = 0

    def send(self, method, params=None, id=None):
        message = {"jsonrpc": "2.0", "method": method, "params": params or {}}
        if id is not None:
            message["id"] = id
        self.process.stdin.write(json.dumps(message) + "\n")
        self.process.stdin.flush()

    def hear(self):
        line = self.process.stdout.readline()
        check(bool(line), "an answer")
        return json.loads(line) if line else {}

    def ask(self, method, params=None):
        self.last += 1
        self.send(method, params, self.last)
        answer = self.hear()
        check(answer.get("id") == self.last, f"{method}: id {answer.get('id')}")
        return answer.get("result", answer.get("error"))

    def call(self, name, **arguments):
        """(went well, the text)"""
        result = self.ask("tools/call", {"name": name, "arguments": arguments})
        return not result["isError"], result["content"][0]["text"]

    def tool(self, name, **arguments):
        """What a tool answers, as JSON; it must go well."""
        ok, text = self.call(name, **arguments)
        check(ok, f"{name}: {text[:400]}")
        return json.loads(text) if ok else {}

    def edit(self, *operations):
        return self.tool("edit_pipeline", operations=list(operations))

    def no(self, name, **arguments):
        """Why a tool would not."""
        ok, text = self.call(name, **arguments)
        check(not ok, f"{name} {arguments}: should be refused")
        return text

    def end(self):
        """Closes its input; (exit code, what it still said, its stderr)."""
        out, err = self.process.communicate(timeout=30)
        return self.process.returncode, [json.loads(l) for l in out.splitlines()], err
