# GstPipeStudio – the window, its command line programs, and the libraries users build with.
#   cmake -S . -B build && cmake --build build -j4 && ctest --test-dir build -j4
cmake_minimum_required(VERSION 3.16)
project(GstPipeStudio VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)                         # clang-tidy, clangd and scripts/lint.sh read it
add_compile_options(-Wall -Wextra)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)                      # the modules are linked into plugins (.so) too
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)   # one folder: the programs find each other beside them

set(GPS_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(GPS_SRC_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/src)            # headers are included as "<module folder>/<file>.h" from here
set(GPS_MODULE_MAP ${CMAKE_BINARY_DIR}/modules.map)          # DEPS and LIBS for clang's layering check (cmake/module.cmake)
option(GPS_LINT "Run clang-tidy and the layering check on every target while it builds" OFF)
if(GPS_LINT)
    find_program(GPS_CLANG_TIDY_EXE clang-tidy REQUIRED)
    set(GPS_CLANG_TIDY ${GPS_CLANG_TIDY_EXE} --quiet)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")                 # clang takes the C++ headers of the GCC that builds
        execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-libgcc-file-name OUTPUT_VARIABLE libgcc OUTPUT_STRIP_TRAILING_WHITESPACE)
        get_filename_component(gcc_dir ${libgcc} DIRECTORY)
        list(APPEND GPS_CLANG_TIDY --extra-arg=--gcc-install-dir=${gcc_dir})
    endif()
endif()
include(cmake/module.cmake)
enable_testing()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0>=1.20 gstreamer-base-1.0>=1.20)
pkg_check_modules(GST_VIDEO REQUIRED IMPORTED_TARGET gstreamer-video-1.0>=1.20)  # gst.pretend: regions of interest
# The window (qtui, ui.*, programs/gstpipestudio) needs Qt 6; without it the engine and the other programs are still built.
option(GPS_REQUIRE_QT "Fail when Qt 6 is not found instead of leaving the window out (Docker, CI)" OFF)
if(GPS_REQUIRE_QT)
    find_package(Qt6 6.8 REQUIRED COMPONENTS DBus Widgets Test)
else()
    find_package(Qt6 6.8 QUIET COMPONENTS DBus Widgets Test)
endif()
if(TARGET Qt6::Widgets AND NOT TARGET Qt6::GuiPrivate)  # qtui.scale's; from Qt 6.10 on it is asked for by itself
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()

# What users build with; their own tests run on their own (cmake -S sdk/element, cmake -S sdk/runtime).
set(GPS_ELEM_BUILD_TESTS OFF)
set(GPS_RUNTIME_BUILD_TESTS OFF)
add_subdirectory(sdk/runtime runtime)
add_subdirectory(sdk/element sdk)  # in <build>/sdk, beside bin: where gps-element looks for it

# What comes with the programs, beside bin too (os::places): the examples, and every licence of what the .deb carries.
file(GLOB examples RELATIVE ${GPS_REPO_ROOT}/examples CONFIGURE_DEPENDS examples/*.conf examples/monitoring/0*.conf)
foreach(example IN LISTS examples)
    configure_file(examples/${example} ${CMAKE_BINARY_DIR}/examples/${example} COPYONLY)
endforeach()
file(GLOB licenses RELATIVE ${GPS_REPO_ROOT}/packaging/licenses CONFIGURE_DEPENDS packaging/licenses/*.txt)
foreach(license IN LISTS licenses)
    configure_file(packaging/licenses/${license} ${CMAKE_BINARY_DIR}/licenses/${license} COPYONLY)
endforeach()
configure_file(LICENSE ${CMAKE_BINARY_DIR}/licenses/GstPipeStudio.txt COPYONLY)

add_subdirectory(src)
gps_write_module_map()
if(Qt6_FOUND)
    add_subdirectory(packaging)  # the .deb (scripts/make_deb.sh)
endif()

add_test(NAME architecture.uses COMMAND python3 ${GPS_REPO_ROOT}/scripts/check_uses.py)
add_test(NAME architecture.uses_test COMMAND python3 ${GPS_REPO_ROOT}/scripts/tests/check_uses_test.py)
add_test(NAME architecture.guide COMMAND python3 ${GPS_REPO_ROOT}/scripts/module_guide.py --check)
set_tests_properties(architecture.uses architecture.uses_test architecture.guide PROPERTIES LABELS architecture)
add_test(NAME examples COMMAND python3 ${GPS_REPO_ROOT}/tests/examples/examples_test.py
         ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} ${GPS_SRC_ROOT}/testing/make_fixtures.sh ${GPS_REPO_ROOT}/examples)
set_tests_properties(examples PROPERTIES LABELS examples TIMEOUT 180
                     ENVIRONMENT "PYTHONPATH=${GPS_SRC_ROOT}/testing;GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody")
add_test(NAME guide COMMAND python3 ${GPS_REPO_ROOT}/tests/guide/guide_test.py
         ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} ${GPS_REPO_ROOT}/docs/guide ${GPS_REPO_ROOT}/examples
         $<TARGET_FILE_DIR:gstgpsconf>)
set_tests_properties(guide PROPERTIES LABELS guide TIMEOUT 180)
# With a graphics card (docker/dev.sh deepstream); skipped where there is no DeepStream.
foreach(group elements model)
    add_test(NAME deepstream.${group} COMMAND python3 ${GPS_REPO_ROOT}/tests/deepstream/deepstream_test.py
             ${CMAKE_RUNTIME_OUTPUT_DIRECTORY} $<TARGET_FILE_DIR:gstgpsconf> ${CMAKE_BINARY_DIR}/ds-cache ${group})
    set_tests_properties(deepstream.${group} PROPERTIES LABELS deepstream SKIP_RETURN_CODE 77 TIMEOUT 1500 RUN_SERIAL TRUE
                         ENVIRONMENT "PYTHONPATH=${GPS_SRC_ROOT}/testing")
endforeach()
