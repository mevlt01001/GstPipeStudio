#!/usr/bin/env python3
"""gps-ship with the real tools: packages made, then used as a host program, gst-inspect-1.0
and gst-launch-1.0 use them. argv: bin/."""
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

from clitest import check, check_eq, conf, finish

bin = os.path.abspath(sys.argv[1])
tmp = tempfile.mkdtemp(prefix="gps-ship-test-")
USAGE = "gps-ship <pipeline.conf> <name> <folder> [--version <text>] [--description <text>] [--plugins <folder>]"
KEYS = ["status", "message", "name", "library", "guide", "example", "params", "ports", "diagnostics", "readable"]
FILES = [
    "INTEGRATION.md",
    "example_host.cpp",
    "gps/dependencies.json",
    "gps/manifest.json",
    "cpp/CMakeLists.txt",
    "include/gps_runtime/abi.h",
    "include/gps_runtime/opencv.hpp",
    "include/gps_runtime/pipeline.hpp",
    "python/README.md",
    "python/example_host.py",
    "python/gps_runtime/__init__.py",
    "python/gps_runtime/_abi.py",
    "python/gps_runtime/_video.py",
    "python/pyproject.toml",
    "src/pipeline.cpp",
]
ENV = {k: v for k, v in os.environ.items() if k not in ("GST_PLUGIN_PATH", "GST_PLUGIN_PATH_1_0", "GPS_PACKAGE_KIT_DIR", "GPS_TEMPLATE_PATH")}
ENV["GST_REGISTRY"] = os.path.join(tmp, "registry.bin")
DEMO = conf([("v", "videotestsrc", {"num-buffers": 3}), ("k", "fakesink", {})], [("v", "src", "k", "sink")], [("frames", "v.num-buffers")])

# A host program: what <library> does with frames pushed into its sink port, or just until its end.
HOST = r"""
#include "gps_runtime/pipeline.hpp"
#include <atomic>
#include <iostream>
int main(int argc, char** argv) {
    std::string err;
    auto p = gps::runtime::Pipeline::open(argv[1], &err);
    if (!p) { std::cout << "open: " << err << std::endl; return 1; }
    for (const auto& one : p->manifest().params) std::cout << "param " << one.name << " " << one.type << " " << p->getParam(one.name).value_or("?") << std::endl;
    std::atomic<int> frames{0}; std::atomic<size_t> bytes{0};
    std::string in;
    for (const auto& port : p->manifest().ports) {
        if (port.direction == GPS_PORT_SINK) in = port.name;
        else p->setFrameCallback(port.name, [&](const std::string&, const gps::runtime::FrameView& f) { ++frames; bytes += f.size; });
    }
    if (!p->start(&err)) { std::cout << "start: " << err << std::endl; return 1; }
    std::cout << "started" << std::endl;
    const std::string data(384, 'x');
    for (int i = 0; !in.empty() && i < 5; ++i)
        if (!p->pushFrame(in, reinterpret_cast<const uint8_t*>(data.data()), data.size(), i * 40000000ull, "video/x-raw,format=I420,width=16,height=16,framerate=25/1", &err)) std::cout << "push: " << err << std::endl;
    if (!in.empty()) p->sendEos();
    const bool ended = p->waitForEos(argc > 2 ? std::stoi(argv[2]) : 10000, &err);
    std::cout << (ended ? "eos" : "wait: " + err) << std::endl;
    const auto m = p->metrics();
    uint64_t through = 0;
    for (const auto& e : m.elements) through += e.inputBuffers + e.outputBuffers;
    std::cout << "frames " << frames << " bytes " << bytes << " buffers " << through << std::endl;
    return ended ? 0 : 1;
}
"""


def write(path, text):
    path = os.path.join(tmp, path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    return path


def run(*args, cwd=tmp, **env):
    p = subprocess.run(args, capture_output=True, text=True, errors="replace", env={**ENV, **env}, cwd=cwd, timeout=100)
    return p.returncode, p.stdout, p.stderr


def ship(*args, **env):
    code, out, err = run(os.path.join(bin, "gps-ship"), *args, **env)
    lines = out.splitlines()
    check_eq(len(lines), 1, f"{args}: lines on stdout")
    return code, json.loads(lines[0]) if lines else {}, err


def packed(text, name, folder, *args, **env):
    code, d, err = ship(write(name + ".conf", text), name, folder, *args, **env)
    check((code, list(d), d.get("status"), d.get("message")) == (0, KEYS, "ok", ""), f"{name}: {code} {d} {err[-1500:]}")
    check(not any(x.startswith("gps-ship-") and not x.startswith("gps-ship-test-") for x in os.listdir(os.path.join(tmp, "t"))), f"{name}: left in TMPDIR")
    return d


def refused(why, *args, **env):
    code, d, _ = ship(*args, **env)
    check(code == 1 and list(d) == KEYS and d["status"] == "error" and why in d["message"] and not d["library"], f"{why!r}: {code} {d}")


def tree(folder):
    return sorted(os.path.relpath(os.path.join(f, n), folder) for f, _, names in os.walk(folder) for n in names)


def content(folder):
    return {n: hashlib.sha256(open(os.path.join(folder, n), "rb").read()).hexdigest() for n in tree(folder)}


def hosted(library, *args, **env):
    return run(os.path.join(tmp, "host"), library, *args, **env)


try:
    os.mkdir(os.path.join(tmp, "t"))
    ENV["TMPDIR"] = os.path.join(tmp, "t")
    demo = write("demo.conf", DEMO)

    # ---- a package: a source, a sink, a parameter
    d = packed(DEMO, "test_export", "out/one", "--version", "0.2.0", "--description", 'Unit "test" \\ ü')
    out = os.path.join(tmp, "out/one")
    check_eq(d["library"], os.path.join(out, "libtest_export.so"), "the library")
    check_eq((d["name"], d["guide"], d["example"], d["ports"], d["diagnostics"]),
             ("test_export", os.path.join(out, "INTEGRATION.md"), os.path.join(out, "example_host.cpp"), [], []), "the reply")
    check_eq(d["params"], [{"name": "frames", "element": "v", "property": "num-buffers", "type": "int64", "default": "3"}], "parameters")
    check_eq(tree(out), sorted(FILES + ["libtest_export.so"]), "its folder")
    with open(os.path.join(out, "gps/manifest.json")) as manifest:
        check_eq(json.load(manifest)["params"], d["params"], "exported parameters")
    with open(os.path.join(out, "gps/dependencies.json")) as dependencies:
        check_eq(json.load(dependencies)["gstreamerElements"], ["fakesink", "videotestsrc"], "target elements")
    # A host with no build-tree Python modules or plugin search path.
    code, text, err = run(sys.executable, "-B", os.path.join(out, "python/example_host.py"),
                          d["library"], "frames=7", PYTHONPATH="")
    check(code == 0 and "'input_buffers': 7" in text, f"Python host: {text} {err}")
    for command in [("cmake", "-S", os.path.join(out, "cpp"), "-B", "host-build"),
                    ("cmake", "--build", "host-build", "-j4"),
                    ("host-build/example_host", d["library"])]:
        code, text, err = run(*command)
        check(code == 0, f"CMake host: {text} {err}")
    guide = open(d["guide"]).read()
    command = re.search(r"^g\+\+ .*$", guide, re.M)
    code, _, err = run(*command.group(0).split(), cwd=out) if command else (1, "", "no g++ line")
    check_eq(code, 0, f"the guide's own command: {err[-500:]}")
    code, text, err = run("./example_host", "./libtest_export.so", cwd=out)
    check_eq((code, text, err), (0, "Loaded test_export v0.2.0\n", ""), "the example")
    code, text, _ = run(os.path.join(out, "example_host"), d["library"])
    check_eq((code, text), (0, "Loaded test_export v0.2.0\n"), "the example, from elsewhere")
    os.remove(os.path.join(out, "example_host"))
    code, text, err = run("gst-inspect-1.0", "test_export", GST_PLUGIN_PATH=out)
    check(code == 0 and re.search(r"frames\s+: v\.num-buffers", text) and 'Unit "test" \\ ü' in text, f"gst-inspect: {text[:600]} {err}")
    code, _, err = run("gst-launch-1.0", "-q", "test_export", "frames=2", GST_PLUGIN_PATH=out)
    check_eq(code, 0, f"gst-launch: {err[-300:]}")
    names = run("nm", "-D", "--defined-only", d["library"])[1].split()[2::3]
    check_eq(sorted(names), ["gps_pipeline_get_module_v1", "gst_plugin_test_export_get_desc"], "all it exports")
    check("NODELETE" in run("readelf", "-d", d["library"])[1], "stays in memory once loaded")
    check(not re.search(r"gps|libstudio", run("ldd", d["library"])[1].replace("libtest_export", "").replace(tmp, "")), "needs none of us")

    with open(os.path.join(tmp, "host.cpp"), "w") as f:
        f.write(HOST)
    code, _, err = run("g++", "-std=c++17", "host.cpp", os.path.join(out, "src/pipeline.cpp"), "-I" + os.path.join(out, "include"), "-ldl", "-lpthread", "-o", "host")
    check_eq(code, 0, f"a host: {err[-500:]}")
    code, text, _ = hosted(d["library"])
    check_eq((code, text), (0, "param frames 2 3\nstarted\neos\nframes 0 bytes 0 buffers 6\n"), "in a host")

    # ---- both ends open
    d = packed(conf([("c", "videoconvert", {}), ("s", "videoscale", {})], [("c", "src", "s", "sink", "video/x-raw,format=I420")]), "flt", "out/flt")
    check_eq([(p["name"], p["direction"], p["element"], p["pad"]) for p in d["ports"]], [("c_sink", "sink", "c", "sink"), ("s_src", "src", "s", "src")], "its ports")
    check(all("video/x-raw" in p["caps"] for p in d["ports"]), "their caps")
    raw = os.path.join(tmp, "out.raw")
    code, _, err = run("gst-launch-1.0", "-q", "videotestsrc", "num-buffers=3", "!", "video/x-raw,format=I420,width=16,height=16", "!", "flt", "!",
                       "video/x-raw,format=I420,width=16,height=16", "!", "filesink", "location=" + raw, GST_PLUGIN_PATH=os.path.dirname(d["library"]))
    check_eq((code, os.path.exists(raw) and os.path.getsize(raw)), (0, 3 * 384), f"in the middle: {err[-300:]}")
    code, text, _ = hosted(d["library"])
    check_eq((code, text.splitlines()[:2]), (0, ["started", "eos"]), f"frames: {text}")
    check("frames 5 bytes 1920 " in text, f"frames in and out: {text}")

    code, text, err = run(sys.executable, "-B", "-c", """
from gps_runtime import Pipeline
with Pipeline('./libflt.so') as pipe:
    pipe.start()
    pixels = bytes(range(128)) * 3
    pipe.push_frame('c_sink', pixels, pts_ns=123, caps='video/x-raw,format=I420,width=16,height=16,framerate=25/1')
    frame = pipe.read_frame('s_src')
    assert frame.data == pixels and frame.pts_ns == 123
    pipe.send_eos()
    pipe.wait_for_eos()
""", cwd=os.path.dirname(d["library"]), PYTHONPATH="python")
    check(code == 0, f"Python input and output: {text} {err}")

    # ---- templates, as in gps-run
    head = "[gstpipestudio]\nversion=1\n\n"
    write("lib/cam.conf", head + "[element:v]\nfactory=videotestsrc\nprop.num-buffers=9\n\n[element:f]\nfactory=capsfilter\n\n"
          "[link:0]\nsrc=v\nsrcpad=src\nsink=f\nsinkpad=sink\ncaps=video/x-raw, width=(int)320\n\n[expose:width]\ntarget=v.src.caps.width\n")
    used = (head + "[template:cam#1]\ntemplate=cam\nprop.width=64\n\n[element:k]\nfactory=fakesink\n\n"
            "[link:0]\nsrc=cam#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n[expose:n]\ntarget=cam#1.v.num-buffers\n")
    refused("template cam: not found in", write("used.conf", used), "used", "out/used")
    d = packed(used, "used", "out/used", GPS_TEMPLATE_PATH=os.path.join(tmp, "lib"))
    check_eq([(x["name"], x["property"], x["default"]) for x in d["params"]], [("n", "num-buffers", "9")], "a parameter through a template")
    code, text, _ = hosted(d["library"])
    check_eq((code, text.splitlines()[:3]), (0, ["param n 2 9", "started", "eos"]), f"a template, opened: {text}")

    # ---- a custom element goes along, and is found beside the package
    plugins = os.path.join(tmp, "plugins")
    definition = write("sdkfilter.json", json.dumps({"id": "shipfilter", "longName": "Ship", "ports": [{"name": "sink"}, {"name": "src", "direction": "Src"}],
                                                     "properties": [{"name": "level", "type": "Int", "default": "4", "min": "0", "max": "9"}]}))
    for args in (["new", definition], ["build", "shipfilter"]):
        code, text, err = run(os.path.join(bin, "gps-element"), "--plugins", plugins, *args)
        check_eq(code, 0, f"gps-element {args[0]}: {text} {err[-800:]}")
    custom = conf([("v", "videotestsrc", {"num-buffers": 3}), ("p", "shipfilter", {}), ("k", "fakesink", {})],
                  [("v", "src", "p", "sink"), ("p", "src", "k", "sink")], [("strength", "p.level")])
    refused("There is no element shipfilter", write("own.conf", custom), "own", "out/own", "--plugins", plugins)  # built, not installed
    code, text, _ = run(os.path.join(bin, "gps-element"), "--plugins", plugins, "install", "shipfilter")
    check_eq(code, 0, f"install: {text}")
    d = packed(custom, "own", "out/own", "--plugins", plugins)
    out = os.path.join(tmp, "out/own")
    check_eq(d["params"], [{"name": "strength", "element": "p", "property": "level", "type": "int64", "default": "4"}], "its parameter")
    check("plugins/libgstshipfilter.so" in tree(out), f"taken along: {tree(out)}")
    shutil.rmtree(plugins)
    code, text, _ = hosted(d["library"])
    check_eq((code, text.splitlines()[:3]), (0, ["param strength 2 4", "started", "eos"]), f"a host with no plugin path: {text}")
    code, text, err = run("gst-inspect-1.0", "own", GST_PLUGIN_PATH=out)
    check(re.search(r"strength\s+: p\.level.*\n.*\n\s+Integer\. Range: 0 - 9 Default: 4", text), f"its type: {text[-900:]}")
    code, _, err = run("gst-launch-1.0", "-q", "own", "strength=2", GST_PLUGIN_PATH=out)
    check_eq(code, 0, f"gst-launch: {err[-300:]}")

    # ---- packaged again while a host runs the old one, and while GStreamer sees the folder
    forever = DEMO.replace("num-buffers=3", "num-buffers=-1").replace("factory=videotestsrc", "factory=videotestsrc\nprop.is-live=true")
    d = packed(forever, "again", "out/again")
    out = os.path.join(tmp, "out/again")
    host = subprocess.Popen([os.path.join(tmp, "host"), d["library"], "20000"], stdout=subprocess.PIPE, text=True, env=ENV)
    check_eq([host.stdout.readline(), host.stdout.readline()], ["param frames 2 -1\n", "started\n"], "the old one runs")
    write("out/again/mine.txt", "mine")
    d = packed(DEMO.replace("=3", "=5"), "again", "out/again", GST_PLUGIN_PATH=out)
    time.sleep(0.5)
    check(host.poll() is None, "the old one goes on")
    host.kill()
    host.wait()
    host.stdout.close()
    check_eq(hosted(d["library"])[1].splitlines()[0], "param frames 2 5", "the new one")
    check(os.path.exists(os.path.join(out, "mine.txt")), "what else is there stays")

    # ---- what is refused leaves the folder as it was
    before = content(out)
    refused("The name videotestsrc is already", demo, "videotestsrc", out)
    refused("must start with a lowercase letter", demo, "Again", out)
    refused('must not start with "gst"', demo, "gstagain", out)
    refused("Output directory cannot be empty.", demo, "again", "")
    refused("Parameter n: v.nope is not a property that can be set.", write("bad.conf", DEMO.replace("v.num-buffers", "v.nope").replace("expose:frames", "expose:n")), "again", out)
    refused("The package kit was not found.", demo, "again", out, GPS_PACKAGE_KIT_DIR="nokit")
    refused("cannot read", "none.conf", "again", out)
    refused("The name again is already", write("self.conf", conf([("v", "again", {})], [])), "again", out, GST_PLUGIN_PATH=out)
    kit = os.path.join(tmp, "kit")
    shutil.copytree(os.path.join(bin, "../kit"), kit)
    packed(DEMO, "elsewhere", "out/elsewhere", GPS_PACKAGE_KIT_DIR="kit")  # from where it is started
    write("kit/module.h", "#error broken\n")
    code, r, _ = ship(demo, "again", out, GPS_PACKAGE_KIT_DIR=kit)
    check(code == 1 and r["message"] == "Module compilation failed." and any("broken" in x["message"] and x["severity"] == "error" for x in r["diagnostics"]), f"broken: {r}")
    check_eq(content(out), before, "the folder is as it was")

    # ---- stopped
    p = subprocess.Popen([os.path.join(bin, "gps-ship"), demo, "again", out], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=ENV)
    for line in p.stderr:
        if "cmake -S" in line:
            break
    p.send_signal(signal.SIGINT)
    text = p.communicate(timeout=20)[0]
    r = json.loads(text)
    check_eq((p.returncode, r["status"], r["message"]), (1, "error", "The packaging was stopped."), "SIGINT")
    check_eq(content(out), before, "stopped: the folder is as it was")
    check_eq(os.listdir(os.path.join(tmp, "t")), [], "nothing is left in TMPDIR")

    # ---- usage
    for args in ([], [demo], [demo, "a"], [demo, "a", "b", "c"], [demo, "a", "b", "--what"], [demo, "a", "b", "--version"], [demo, "a", "b", "--plugins"]):
        code, r, err = ship(*args)
        check_eq((code, r, err), (2, {"error": USAGE}, USAGE + "\n"), f"usage {args}")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(finish("cli_ship_test"))
