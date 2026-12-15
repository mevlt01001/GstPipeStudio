#!/usr/bin/env python3
"""check_uses_test.py – check_uses.py on small trees: each rule broken once, and a clean tree."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import check_uses  # noqa: E402


def tree(files):
    """A temporary v3 root holding files ({relative path: text})."""
    root = tempfile.mkdtemp()
    for rel, text in files.items():
        path = os.path.join(root, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(text)
    return root


CLEAN = {
    "a/x/CMakeLists.txt": "gps_module(a.x SOURCES x.cc)\n",
    "a/x/x.h": "#pragma once\n",
    "b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x)\n",
    "b/y/y.cc": '#include "a/x/x.h"\n',
    "gst/base/CMakeLists.txt": "gps_module(gst.base SOURCES gst.cc LIBS PkgConfig::GST)\n",
    "gst/base/gst.h": "#pragma once\n#include <gst/gst.h>\n",
    "gst/base/gst.cc": "#include <gst/gst.h>\n",
    "gates/run/CMakeLists.txt": "gps_program(gates.run gps-run SOURCES main.cc\n            DEPS b.y gst.base)\n",
    "gates/run/main.cc": '#include "b/y/y.h"\n#include "gst/base/gst.h"\n',
}


def problems(changes):
    files = dict(CLEAN)
    files.update(changes)
    return check_uses.check(tree(files))[1]


class CheckUsesTest(unittest.TestCase):
    def test_clean_tree(self):
        mods, found, levels, unused = check_uses.check(tree(CLEAN))
        self.assertEqual(found, [])
        self.assertEqual(unused, [])
        self.assertEqual(mods["gates.run"]["deps"], ["b.y", "gst.base"])  # the program name is not a dependency
        self.assertEqual((levels["a.x"], levels["b.y"], levels["gates.run"]), (0, 1, 2))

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

    def test_inner_folder_holds_no_code(self):
        self.assertIn("a.x.in: inside module a.x; inner folders hold no code",
                      problems({"a/x/in/CMakeLists.txt": "gps_module(a.x.in SOURCES in.cc)\n"}))

    def test_cycle(self):
        found = problems({"a/x/CMakeLists.txt": "gps_module(a.x SOURCES x.cc DEPS b.y)\n"})
        self.assertTrue(any(p.startswith("cycle through") for p in found), found)

    def test_gstreamer_library_only_in_gst_modules(self):
        self.assertIn("b.y: LIBS PkgConfig::GST; GStreamer belongs to gst.* modules",
                      problems({"b/y/CMakeLists.txt": "gps_module(b.y SOURCES y.cc DEPS a.x LIBS PkgConfig::GST)\n"}))

    def test_gstreamer_only_in_face_headers(self):
        found = problems({"gst/base/other.h": "#pragma once\n#include <gst/gst.h>\n",
                          "gst/base/tests/fake.h": "#pragma once\n#include <gst/gst.h>\n"})
        self.assertEqual(found, ["gst/base/other.h: includes <gst/gst.h>; only gst/base/gst.h, gst/value/value.h show "
                                 "GStreamer"])

    def test_unused_dependency_is_listed(self):
        files = dict(CLEAN)
        files["b/y/y.cc"] = "int y;\n"
        _, found, _, unused = check_uses.check(tree(files))
        self.assertEqual(found, [])
        self.assertEqual(unused, ["b.y: DEPS a.x, which none of its files includes"])


if __name__ == "__main__":
    unittest.main()
