#!/usr/bin/env python3
"""check_uses_test.py – check_uses.py on small trees: each rule broken once, and a clean tree."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import check_uses  # noqa: E402


def with_head(rel, body):
    """A C++ file at <rel> as rule 4 wants it around body."""
    head = f"// {os.path.basename(rel)} – a test file.\n{check_uses.LICENSE}\n"
    if not rel.endswith(".h"):
        return head + body
    guard = "GPS_" + "".join(c if c.isalnum() else "_" for c in rel.upper()) + "_"
    return f"{head}#ifndef {guard}\n#define {guard}\n{body}\n#endif  // {guard}\n"


def tree(files):
    """A temporary source root holding files ({relative path: text}); a C++ text gets its head unless it has one."""
    root = os.path.join(tempfile.mkdtemp(), "src")
    for rel, text in files.items():
        path = os.path.join(root, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if rel.endswith(check_uses.CXX) and not text.startswith("//"):
            text = with_head(rel, text)
        with open(path, "w") as f:
            f.write(text)
    return root


CLEAN = {
    "a/x/CMakeLists.txt": "gps_module(a.x SOURCES x.cc)\n",
    "a/x/x.h": "",
    "b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x)\n",
    "b/y/y.cc": '#include "a/x/x.h"\n',
    "gst/base/CMakeLists.txt": "gps_module(gst.base SOURCES gst.cc LIBS PkgConfig::GST)\n",
    "gst/base/gst.h": "#include <gst/gst.h>\n",
    "gst/base/gst.cc": "#include <gst/gst.h>\n",
    "programs/run/CMakeLists.txt": "gps_program(programs.run gps-run SOURCES main.cc\n            DEPS b.y gst.base)\n",
    "programs/run/main.cc": '#include "b/y/y.h"\n#include "gst/base/gst.h"\n',
}


def problems(changes):
    files = dict(CLEAN)
    files.update(changes)
    return check_uses.check(tree(files))[1]


class CheckUsesTest(unittest.TestCase):
    def test_clean_tree(self):
        mods, found, levels = check_uses.check(tree(CLEAN))
        self.assertEqual(found, [])
        self.assertEqual(mods["programs.run"]["deps"], ["b.y", "gst.base"])  # the program name is not a dependency
        self.assertEqual((levels["a.x"], levels["b.y"], levels["programs.run"]), (0, 1, 2))

    def test_folder_follows_the_name(self):
        self.assertIn("a.z: lives in a/x, expected a/z",
                      problems({"a/x/CMakeLists.txt": "gps_module(a.z SOURCES x.cc)\n"}))

    def test_file_names(self):
        self.assertEqual(problems({"a/x/x.cpp": "", "a/x/Big.h": "", "a/x/two-words.cc": "", "a/x/x_y.cc": ""}),
                         ["a/x/Big.h: C++ files are named <lower_case>.cc or .h",
                          "a/x/two-words.cc: C++ files are named <lower_case>.cc or .h",
                          "a/x/x.cpp: C++ files are named <lower_case>.cc or .h"])

    def test_unknown_dependency(self):
        self.assertIn("b.y: DEPS names unknown module a.q",
                      problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x a.q)\n"}))

    def test_test_dependency(self):  # a module of the tests' headers only: neither a DEPS nor unknown
        self.assertEqual(problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x TEST_DEPS gst.base)\n"}), [])
        self.assertIn("b.y: TEST_DEPS names unknown module a.q",
                      problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x TEST_DEPS a.q)\n"}))

    def test_inner_folder_holds_no_code(self):
        self.assertIn("a.x.in: inside module a.x; inner folders hold no code",
                      problems({"a/x/in/CMakeLists.txt": "gps_module(a.x.in SOURCES in.cc)\n"}))

    def test_cycle(self):
        found = problems({"a/x/CMakeLists.txt": "gps_module(a.x SOURCES x.cc DEPS b.y)\n"})
        self.assertTrue(any(p.startswith("cycle through") for p in found), found)

    def test_gstreamer_library_only_in_gst_modules(self):
        self.assertIn("b.y: LIBS PkgConfig::GST; GStreamer belongs to gst.* modules",
                      problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x LIBS PkgConfig::GST)\n"}))

    def test_qt_only_in_the_studio_window(self):
        ok = {"qtui/CMakeLists.txt": "gps_module(qtui SOURCES theme.cc LIBS Qt6::Widgets)\n"
                                     "gps_test(qtui theme_test tests/theme_test.cc LIBS Qt6::Test)\n",
              "ui/canvas/CMakeLists.txt": "gps_module(ui.canvas SOURCES canvas.cc LIBS Qt6::Widgets)\n",
              "programs/gstpipestudio/CMakeLists.txt": "gps_program(programs.gstpipestudio gstpipestudio SOURCES main.cc "
                                                    "LIBS Qt6::Widgets)\n"}
        self.assertEqual(problems(ok), [])
        found = problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x LIBS Qt6::Core)\n"
                                               "gps_test(b.y y_test tests/y_test.cc LIBS Qt6::Test)\n"})
        self.assertEqual(found, ["b.y: LIBS Qt6::Core; Qt belongs to qtui, ui.* and programs.gstpipestudio",
                                 "b.y: LIBS Qt6::Test; Qt belongs to qtui, ui.* and programs.gstpipestudio"])

    def test_gstreamer_only_in_face_headers(self):
        found = problems({"gst/base/other.h": "#include <gst/gst.h>\n", "gst/base/tests/fake.h": "#include <gst/gst.h>\n"})
        self.assertEqual(found, ["gst/base/other.h: includes <gst/gst.h>; only gst/base/gst.h, gst/value/value.h show "
                                 "GStreamer"])

    def test_file_heads(self):
        good = with_head("a/x/x.h", "int x;")
        self.assertEqual(problems({"a/x/x.h": good}), [])
        cases = {
            good.replace("// x.h – a test file.", "// y.h – a test file."): "the first line is its job: // x.h – <job>",
            good.replace("// x.h – a test file.\n", "// x.h – a test file.\n" + check_uses.LICENSE + "\n// More.\n", 1)
                .replace(check_uses.LICENSE + "\n#ifndef", "#ifndef"): "its top comment ends with " + check_uses.LICENSE,
            good.replace("GPS_A_X_X_H_", "X_H"): "guarded by #ifndef/#define GPS_A_X_X_H_ after its top comment, "
                                                     "#endif  // GPS_A_X_X_H_ last",
            "// x.h – a test file.\n" + check_uses.LICENSE + "\n#pragma once\n": "guarded by #ifndef/#define "
                "GPS_A_X_X_H_ after its top comment, #endif  // GPS_A_X_X_H_ last",
        }
        for text, why in cases.items():
            self.assertEqual(problems({"a/x/x.h": text}), ["a/x/x.h: " + why], text)

    def test_unused_dependency(self):
        files = dict(CLEAN)
        files["b/y/y.cc"] = "int y;\n"
        self.assertEqual(problems(files), ["b.y: DEPS a.x, which none of its files includes"])


if __name__ == "__main__":
    unittest.main()
