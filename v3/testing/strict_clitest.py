"""Runs one of v2's CLI tests (tests/cli/*_test.py) as it is, and fails when one of its checks failed: some of them
never turn clitest's count of failures into an exit code.   strict_clitest.py <test.py> <its arguments...>"""
import os
import runpy
import sys

test = os.path.abspath(sys.argv[1])
sys.argv = sys.argv[1:]
sys.path.insert(0, os.path.dirname(test))
import clitest  # noqa: E402  the module the test counts in

runpy.run_path(test, run_name="__main__")
if not clitest.checks:
    sys.exit(f"{test}: no check ran")
sys.exit(clitest.finish(os.path.basename(test)))
