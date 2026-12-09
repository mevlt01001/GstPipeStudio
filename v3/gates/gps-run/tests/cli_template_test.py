"""gps-run and gps-update on .conf files that reference templates (v2 never tested this,
docs/v3/evidence/hydrogen-step2-templates-gstgpsconf.md C): the project's templates/ folder, GPS_TEMPLATE_PATH,
a nested reference, parameters, a run-time parameter through a member, and the errors. With a second argument (the
plugin folder) also libgstgpsconf.so: a referencing .conf is an element too."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

failures = 0


def check(cond, text):
    global failures
    if not cond:
        failures += 1
        print("FAIL", text)


def run(exe, *args, env=None):
    p = subprocess.run([exe, *args], capture_output=True, text=True, errors="replace", timeout=60,
                       env=dict(os.environ, **(env or {})))
    lines = [l for l in p.stdout.split("\n") if l]
    return p.returncode, json.loads(lines[-1]) if lines else {}


def write(path, text):
    with open(path, "w") as f:
        f.write("[gstpipestudio]\nversion=1\n\n" + text)


CAM = ("[element:v]\nfactory=videotestsrc\nprop.num-buffers=100000\n\n[element:f]\nfactory=capsfilter\n\n"
       "[link:0]\nsrc=v\nsrcpad=src\nsink=f\nsinkpad=sink\ncaps=video/x-raw, width=(int)320, height=(int)240\n\n"
       "[expose:frames]\ntarget=v.num-buffers\n\n[expose:width]\ntarget=v.src.caps.width\n")


def project(name, ref_keys, extra=""):
    return (f"[template:cam#1]\ntemplate={name}\n{ref_keys}\n[element:k]\nfactory=fakesink\n\n"
            "[link:0]\nsrc=cam#1\nsrcpad=f.src\nsink=k\nsinkpad=sink\n\n" + extra)


def main():
    run_exe, update_exe = os.path.join(sys.argv[1], "gps-run"), os.path.join(sys.argv[1], "gps-update")
    base = tempfile.mkdtemp(prefix="gps-v3-templates-")
    proj, lib = os.path.join(base, "project"), os.path.join(base, "lib")
    os.makedirs(os.path.join(proj, "templates"))
    os.makedirs(lib)
    try:
        # the project's own templates/ folder; parameters set by the reference
        write(os.path.join(proj, "templates", "cam.conf"), CAM)
        plan = os.path.join(proj, "run.conf")
        write(plan, project("cam", "prop.frames=5\nprop.width=640\n"))
        code, d = run(run_exe, plan)
        check((code, d.get("status")) == (0, "eos"), f"run through a reference: {code} {d}")
        code, d = run(update_exe, plan)
        check(code == 0 and d.get("status") == "ok" and d.get("complete"), f"update through a reference: {d.get('status')} {d.get('message')}")
        widths = [p["caps"] for p in d.get("pads", []) if p["element"].startswith("videotestsrc") and p["isSrc"]]
        check(widths and "width=(int)640" in widths[0], f"the caps-field parameter reached the link: {widths}")

        # a run-time parameter that names a member inside the reference
        write(plan, project("cam", "", "[expose:n]\ntarget=cam#1.v.num-buffers\n"))
        code, d = run(run_exe, plan, "n=3")
        check((code, d.get("status")) == (0, "eos"), f"run-time parameter through a member: {code} {d}")

        # the library: only with GPS_TEMPLATE_PATH; a nested reference inside it
        write(os.path.join(lib, "rig.conf"), "[template:c#1]\ntemplate=cam\nprop.frames=5\n\n[expose:frames]\ntarget=c#1.v.num-buffers\n")
        write(os.path.join(lib, "cam.conf"), CAM)
        shutil.rmtree(os.path.join(proj, "templates"))
        # rig's own members are the names its inner copy was placed under (videotestsrc_0, capsfilter_1), as in v2
        write(plan, "[template:rig#1]\ntemplate=rig\nprop.frames=4\n\n[element:k]\nfactory=fakesink\n\n"
                    "[link:0]\nsrc=rig#1\nsrcpad=capsfilter_1.src\nsink=k\nsinkpad=sink\n")
        code, d = run(run_exe, plan, env={"GPS_TEMPLATE_PATH": ""})
        check(code == 1 and d.get("status") == "error" and "template rig: not found in" in d.get("message", ""), f"no library: {code} {d}")
        code, d = run(update_exe, plan, env={"GPS_TEMPLATE_PATH": ""})
        check(code == 0 and d.get("status") == "error" and "run.conf" in d.get("message", ""), f"update, no library: {d}")
        code, d = run(run_exe, plan, env={"GPS_TEMPLATE_PATH": "/nonexistent:" + lib})
        check((code, d.get("status")) == (0, "eos"), f"run with a nested library reference: {code} {d}")

        # the plugin: the same reference, as an element of gst-launch-1.0
        if len(sys.argv) > 2:
            confs = os.path.join(base, "confs")
            os.makedirs(os.path.join(confs, "templates"))
            write(os.path.join(confs, "templates", "cam.conf"), CAM)
            env = dict(os.environ, GST_PLUGIN_PATH=sys.argv[2], GPS_PIPELINE_PATH=confs, GPS_TEMPLATE_PATH="",
                       GST_REGISTRY=os.path.join(base, "registry.bin"))
            out = os.path.join(base, "framed.raw")
            sizes = []
            for frames in (1, 3):  # the reference's parameter decides how many frames the element makes
                write(os.path.join(confs, "framed.conf"), project("cam", f"prop.frames={frames}\n").replace(
                    "factory=fakesink\n", "factory=filesink\nprop.location=" + out + "\n"))
                p = subprocess.run(["gst-launch-1.0", "-q", "framed"], capture_output=True, text=True, env=env, timeout=120)
                check(p.returncode == 0, f"plugin element through a reference: {p.stderr[-200:]}")
                sizes.append(os.path.getsize(out) if os.path.exists(out) else -1)
            check(sizes[0] > 0 and sizes[1] == 3 * sizes[0], f"plugin element through a reference, frame counts: {sizes}")

        # problems: a value the field cannot take, a parameter the template does not have, a member it does not have
        for keys, words in (("prop.width=wide\n", "is not a gint"), ("prop.nope=1\n", "has no parameter nope")):
            write(os.path.join(lib, "bad.conf"), CAM)
            write(plan, project("bad", keys))
            code, d = run(run_exe, plan, env={"GPS_TEMPLATE_PATH": lib})
            check(code == 1 and words in d.get("message", ""), f"{keys.strip()}: {code} {d}")
        write(plan, project("cam", "").replace("f.src", "zz.src"))
        code, d = run(run_exe, plan, env={"GPS_TEMPLATE_PATH": lib})
        check(code == 1 and "names a member its template does not have" in d.get("message", ""), f"unknown member: {d}")
    finally:
        shutil.rmtree(base)
    print("cli_template_test:", "FAILED" if failures else "ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
