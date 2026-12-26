"""Build a separate application using only the installed package."""
from pathlib import Path
import subprocess
import sys
import tempfile

cmake, build, dest = sys.argv[1:]
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    prefix = root / "install"
    subprocess.run([cmake, "--install", build, "--prefix", prefix], check=True)
    (root / "CMakeLists.txt").write_text("""
cmake_minimum_required(VERSION 3.16)
project(consumer LANGUAGES CXX)
find_package(GpsRuntimeSdk CONFIG REQUIRED)
if(NOT TARGET GpsRuntimeSdk::gps_runtime_sdk)
    message(FATAL_ERROR "Missing legacy target")
endif()
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE GpsRuntimeSdk::Runtime)
""")
    (root / "main.cpp").write_text("""
#include <gps_runtime/pipeline.hpp>
int main() { return gps::runtime::Pipeline::open("missing.so") ? 1 : 0; }
""")
    subprocess.run([cmake, "-S", root, "-B", root / "build",
                    f"-DGpsRuntimeSdk_DIR={prefix / dest / 'cmake'}"], check=True)
    subprocess.run([cmake, "--build", root / "build", "-j4"], check=True)
    subprocess.run([root / "build/consumer"], check=True)
