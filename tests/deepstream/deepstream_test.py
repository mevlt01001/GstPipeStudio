"""The programs with NVIDIA DeepStream on a real graphics card: pipelines are imported, checked (each pad's caps looked at)
and played; a model finds cars in DeepStream's sample video, and an element written as a script reads what it found.
Usage: deepstream_test.py <bin folder> <plugin folder> <cache folder> elements|model
Exit: 0 passed, 1 not, 77 skipped: no DeepStream here. The first start of a model takes minutes (TensorRT makes an engine
for the card); the engine is kept in the cache folder."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

from clitest import check, check_eq, finish

BIN, PLUGIN, CACHE, GROUP = sys.argv[1:5]
SAMPLES = "/opt/nvidia/deepstream/deepstream/samples"
SKIPPED = 77
NVMM = "video/x-raw(memory:NVMM)"
TMP = tempfile.mkdtemp(prefix="gps-ds-")
ENV = dict(os.environ, GPS_USER_DIR=os.path.join(TMP, "user"))

# A picture in the computer's memory, brought to the card.
RAW = "videotestsrc num-buffers=30 ! video/x-raw,format=I420,width=640,height=480 ! nvvideoconvert"
MUX = "mux.sink_0 nvstreammux name=mux width=640 height=480 batched-push-timeout=40000"
ENCODER = f"{NVMM},format=NV12 ! nvv4l2h264enc ! h264parse"
# Where each pipeline is looked at: the caps of "<factory>.<pad>" hold these words, and not those behind a "!"; the second
# element of a factory is "<factory>2".
PIPELINES = {
    "one picture, drawn on": (
        f"{RAW} ! {MUX} batch-size=1 ! nvmultistreamtiler width=640 height=480 ! nvvideoconvert ! {NVMM},format=RGBA ! nvdsosd ! fakesink",
        {"nvstreammux.sink_0": [NVMM], "nvstreammux.src": [NVMM, "width=(int)640"], "nvmultistreamtiler.src": [NVMM, "height=(int)480"],
         "nvdsosd.sink": [NVMM, "RGBA"]}),
    "made on the card": (
        f"nvvideotestsrc num-buffers=30 ! {MUX} batch-size=1 ! fakesink",
        {"nvvideotestsrc.src": [NVMM], "nvstreammux.src": [NVMM, "width=(int)640"]}),
    "compressed and opened on the card": (
        f"{RAW} ! {ENCODER} ! nvv4l2decoder ! nvvideoconvert ! fakesink",
        {"nvv4l2h264enc.sink": [NVMM, "width=(int)640"], "nvv4l2h264enc.src": ["video/x-h264", "!NVMM"],
         "nvv4l2decoder.src": [NVMM, "NV12", "width=(int)640"]}),
    "two pictures in, two out": (
        f"{RAW} ! {MUX} batch-size=2 ! nvstreamdemux name=demux {RAW} ! mux.sink_1 "
        "demux.src_0 ! queue ! fakesink demux.src_1 ! queue ! fakesink",
        {"nvstreammux.sink_0": [NVMM], "nvstreammux.sink_1": [NVMM], "nvstreamdemux.src_0": [NVMM, "width=(int)640"],
         "nvstreamdemux.src_1": [NVMM, "width=(int)640"]}),
    "shown and compressed at once": (
        f"{RAW} ! tee name=t ! queue ! {MUX} batch-size=1 ! nvmultistreamtiler ! fakesink t. ! queue ! {ENCODER} ! fakesink",
        {"tee.src_0": [NVMM], "tee.src_1": [NVMM], "nvmultistreamtiler.src": [NVMM], "h264parse.src": ["video/x-h264"]}),
    "to the card and back": (
        "videotestsrc num-buffers=30 ! video/x-raw,format=RGBA,width=320,height=240,framerate=15/1 ! nvvideoconvert ! "
        f"{NVMM},format=NV12,width=160,height=120 ! nvvideoconvert ! video/x-raw,format=I420,width=80,height=60 ! fakesink",
        {"nvvideoconvert.sink": ["RGBA", "framerate=(fraction)15/1", "!NVMM"], "nvvideoconvert.src": [NVMM, "width=(int)160"],
         "nvvideoconvert2.src": ["I420", "width=(int)80", "!NVMM"]}),
}


def tool(name, *args, timeout=120, env=ENV):
    """(exit code, the last line of its answer, everything it printed)"""
    p = subprocess.run([os.path.join(BIN, name), *args], capture_output=True, text=True, errors="replace", env=env, timeout=timeout)
    lines = p.stdout.strip().split("\n")
    return p.returncode, json.loads(lines[-1]) if lines[-1].startswith("{") else {}, p.stdout + p.stderr


def imported(name, line, timeout_s=120):
    path = os.path.join(TMP, re.sub(r"\W+", "-", name) + ".conf")
    code, answer, said = tool("gps-import", "--output", path, "--probe-ms", "3000", line, timeout=timeout_s)
    check(code == 0, f"{name}: imported: {answer.get('message', said[-500:])}")
    return path


def factories(path):
    """{element: factory}, in the file's order; the second element of a factory is "<factory>2"."""
    with open(path) as f:
        found = re.findall(r"^\[element:(.+)\]\nfactory=(.+)$", f.read(), flags=re.M)
    seen, out = {}, {}
    for element, factory in found:
        seen[factory] = seen.get(factory, 0) + 1
        out[element] = factory + (str(seen[factory]) if seen[factory] > 1 else "")
    return out


def checked(name, path, wanted, timeout_s=60):
    code, answer, said = tool("gps-check", path, "--timeout-ms", str(timeout_s * 1000), timeout=timeout_s + 30)
    check(code == 0 and answer.get("complete"), f"{name}: checked: {answer.get('message', said[-500:])} {answer.get('refused')}")
    called = factories(path)
    pads = {f"{called[p['element']]}.{p['pad']}": p["caps"] for p in answer.get("pads", [])}
    for pad, words in wanted.items():
        for word in words:
            check((word.lstrip("!") in pads.get(pad, "")) != word.startswith("!"), f"{name}: {pad}: {word} in {pads.get(pad)!r}")


def played(name, path, *params, timeout_s=120):
    code, answer, said = tool("gps-run", path, *params, timeout=timeout_s)
    check(code == 0 and answer.get("status") == "eos", f"{name}: played: {answer.get('message', said[-500:])}")
    return said


def elements():
    for name, (line, wanted) in PIPELINES.items():
        print("--", name)
        path = imported(name, line)
        checked(name, path, wanted)
        played(name, path)

    print("-- memory of the card where only the computer's comes: refused, with the reason")
    path = imported("refused", "videotestsrc num-buffers=30 ! video/x-raw,format=NV12 ! fakesink")
    with open(path) as f:
        text = f.read()
    with open(path, "w") as f:
        f.write(text.replace("caps=video/x-raw,", f"caps={NVMM},"))
    code, answer, _ = tool("gps-check", path, "--timeout-ms", "3000")
    check(code == 0 and not answer["complete"] and "Put nvvideoconvert behind videotestsrc_0." in answer["message"],
          f"what to do is not said: {answer['message']}")
    code, answer, _ = tool("gps-run", path)
    check_eq((code, answer["status"]), (3, "refused"), "played anyway")

    print("-- parameters: from the command line, and as properties of an element")
    path = imported("sized", f"{RAW} ! {MUX} batch-size=1 ! nvvideoconvert ! {ENCODER} ! filesink location=none.h264")
    element = {called: name for name, called in factories(path).items()}
    mux, file = element["nvstreammux"], element["filesink"]
    exposed = [{"op": "expose_param", "name": n, "element": e, "property": p}
               for n, e, p in (("width", mux, "width"), ("height", mux, "height"), ("out", file, "location"))]
    code, answer, _ = tool("gps-edit", "edit", path, json.dumps(exposed))
    check_eq(code, 0, f"parameters: {answer}")

    def size_in(file):
        p = subprocess.run(["gst-launch-1.0", "-v", "filesrc", f"location={file}", "!", "h264parse", "!", "fakesink"],
                           capture_output=True, text=True, timeout=60)
        found = re.search(r"h264parse\d*\.GstPad:src: caps = .*?width=\(int\)(\d+), height=\(int\)(\d+)", p.stdout)
        return found and found.groups()

    small = ("width=320", "height=240")
    for params, size in (((), ("640", "480")), (small, ("320", "240"))):
        file = os.path.join(TMP, size[0] + ".h264")
        played("sized", path, f"out={file}", *params)
        check_eq(size_in(file), size, f"the video made with {params}")
    file = os.path.join(TMP, "element.h264")
    env = dict(ENV, GST_REGISTRY=os.path.join(TMP, "registry.bin"), GST_PLUGIN_PATH=PLUGIN, GPS_PIPELINE_PATH=TMP)
    p = subprocess.run(["gst-launch-1.0", "-q", "sized", f"out={file}", *small], capture_output=True, text=True, env=env, timeout=300)
    check_eq((p.returncode, size_in(file)), (0, ("320", "240")), f"the .conf as an element: {p.stderr[-500:]}")


def model():
    """DeepStream's own sample model, its configuration changed to live in the cache: the engine is written beside it."""
    source = f"{SAMPLES}/models/Primary_Detector"
    os.makedirs(CACHE, exist_ok=True)
    for file in os.listdir(source):
        if not os.path.exists(os.path.join(CACHE, file)):
            shutil.copy(os.path.join(source, file), CACHE)
    with open(f"{SAMPLES}/configs/deepstream-app/config_infer_primary.txt") as f:
        text = f.read()
    key, path = re.search(r"^(onnx-file|tlt-encoded-model)=(.*)$", text, flags=re.M).groups()  # DeepStream 7, or 6
    name = os.path.basename(path)
    engine = f"{name}_b1_gpu0_int8.engine"  # the name nvinfer gives it
    for k, v in ((key, name), ("model-engine-file", engine), ("labelfile-path", "labels.txt"),
                 ("int8-calib-file", "cal_trt.bin"), ("batch-size", "1")):
        text = re.sub(rf"^{k}=.*$", f"{k}={v}", text, flags=re.M)
    config = os.path.join(CACHE, "config_infer_primary.txt")
    with open(config, "w") as f:
        f.write(text)

    first = "" if os.path.exists(os.path.join(CACHE, engine)) else " (the first time: minutes)"
    print(f"-- a model on the sample video, its boxes drawn{first}", flush=True)
    video = (f"filesrc location={SAMPLES}/streams/sample_720p.mp4 ! qtdemux name=file file.video_0 ! h264parse ! nvv4l2decoder ! "
             "mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 height=720 batched-push-timeout=40000 ! "
             f"nvinfer config-file-path={config} ! nvvideoconvert ! ")
    sound = " file.audio_0 ! queue ! fakesink"
    path = imported("model", f"{video}{NVMM},format=RGBA ! nvdsosd ! fakesink sync=false{sound}", timeout_s=900)
    checked("model", path, {"qtdemux.video_0": ["video/x-h264"], "nvv4l2decoder.src": [NVMM, "NV12"],
                            "nvinfer.src": [NVMM, "width=(int)1280"]}, timeout_s=600)
    check(os.path.exists(os.path.join(CACHE, engine)), "the engine is kept")
    played("model", path, timeout_s=300)

    print("-- an element written as a script reads what the model found")
    ports = [{"name": n, "direction": d, "capsPreset": "VideoRaw", "capsDetail": "RGBA"} for n, d in (("sink", "Sink"), ("src", "Src"))]
    with open(os.path.join(TMP, "cars.json"), "w") as f:
        json.dump({"id": "gpscars", "longName": "Cars", "archetype": "VideoFilter", "ports": ports}, f)
    with open(os.path.join(TMP, "cars.gps"), "w") as f:
        f.write("on frame(f):\n    for o in f.objects():\n        if o.confidence > 0.5:\n"
                '            print("saw", o.label, o.confidence, o.left, o.top, o.width, o.height)\n')
    for args in (["new", f"{TMP}/cars.json"], ["set-script", "gpscars", f"{TMP}/cars.gps"], ["build", "gpscars"], ["install", "gpscars"]):
        code, answer, said = tool("gps-element", *args, timeout=300)
        check_eq(code, 0, f"{args[0]}: {answer.get('message', said[-800:])}")
    env = dict(ENV, GST_PLUGIN_PATH=os.path.dirname(answer["module"]), GST_REGISTRY=os.path.join(TMP, "cars.bin"))
    line = f"{video}video/x-raw,format=RGBA ! gpscars ! fakesink sync=false{sound}"
    p = subprocess.run(["gst-launch-1.0", *line.split()], capture_output=True, text=True, timeout=300, env=env)
    check_eq(p.returncode, 0, f"the element in gst-launch-1.0: {p.stderr[-500:]}")
    said = [line.split()[1:] for line in p.stdout.split("\n") if line.startswith("saw ")]
    cars = [[float(n) for n in numbers] for label, *numbers in said if label == "car"]
    print(f"   {len(said)} objects, {len(cars)} of them cars; the first: {said[:1]}")
    check(len(cars) > 500, f"few cars in a street full of them: {len(cars)}")
    check(all(0.5 < sure <= 1 and left >= 0 and top >= 0 and wide > 0 and high > 0 and left + wide <= 1281 and top + high <= 721
              for sure, left, top, wide, high in cars), "a car outside the picture, or no confidence")


def main():
    code, answer, _ = tool("gps-inspect", "element", "nvstreammux")
    if code != 0 or "padTemplates" not in answer:
        print("skipped: there is no nvstreammux here")
        return SKIPPED
    {"elements": elements, "model": model}[GROUP]()
    return finish("deepstream_test " + GROUP)


try:
    sys.exit(main())
finally:
    shutil.rmtree(TMP, ignore_errors=True)
