# GstPipeStudio v3 – built apart from v2 while it grows (docs/v3/module-guide.md, step 1: docs/v3/step1-engine-core.md).
cmake_minimum_required(VERSION 3.16)
project(GstPipeStudioV3 VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)                         # clang-tidy, clangd and v3/scripts/lint.sh read it
add_compile_options(-Wall -Wextra)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)                      # step 2e links the modules into a plugin .so
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)   # one folder: v2's CLI tests start sibling tools

set(GPS_V3_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(GPS_MODULE_MAP ${CMAKE_BINARY_DIR}/modules.map)          # DEPS and LIBS for clang's layering check (cmake/module.cmake)
option(GPS_LINT "Run clang-tidy and the layering check on every v3 target while it builds" OFF)
if(GPS_LINT)
    find_program(GPS_CLANG_TIDY_EXE clang-tidy REQUIRED)
    set(GPS_CLANG_TIDY ${GPS_CLANG_TIDY_EXE} --quiet)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")                 # clang takes the C++ headers of the GCC that builds
        execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-libgcc-file-name OUTPUT_VARIABLE libgcc OUTPUT_STRIP_TRAILING_WHITESPACE)
        get_filename_component(gcc_dir ${libgcc} DIRECTORY)
        list(APPEND GPS_CLANG_TIDY --extra-arg=--gcc-install-dir=${gcc_dir})
    endif()
endif()
get_filename_component(GPS_REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)
include(cmake/module.cmake)
enable_testing()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0>=1.20 gstreamer-base-1.0>=1.20)
pkg_check_modules(GST_VIDEO REQUIRED IMPORTED_TARGET gstreamer-video-1.0>=1.20)  # gst.pretend: regions of interest
# The studio's window (qtui, ui.*, gates/gstpipestudio) needs Qt 6; without it the engine and the tools are still built.
option(GPS_REQUIRE_QT "Fail when Qt 6 is not found instead of leaving the studio out (Docker, CI)" OFF)
if(GPS_REQUIRE_QT)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Test)
else()
    find_package(Qt6 6.5 QUIET COMPONENTS Widgets Test)
endif()

add_library(gps_testing INTERFACE)
target_include_directories(gps_testing INTERFACE ${GPS_V3_ROOT})
gps_map_uses(testing_libs PkgConfig::GST)                     # testing/ also holds the tests' GStreamer plugins
gps_map_block(testing "${GPS_V3_ROOT}/testing/check.h" "${testing_libs}")
add_subdirectory(testing)
set(GPS_ELEM_BUILD_TESTS OFF)  # the SDK's own tests run on their own (cmake -S sdk/element)
set(GPS_RUNTIME_BUILD_TESTS OFF)  # the same of sdk/runtime's
add_subdirectory(${GPS_REPO_ROOT}/sdk/runtime runtime)
add_subdirectory(${GPS_REPO_ROOT}/sdk/element sdk)  # in <build>/sdk, beside bin: where gps-element looks for it

# Leaves only; inner folders group them. Order follows the uses levels.
foreach(m commands layoutengine geometry json calls cppliteral identifier os/cli os/clock os/files os/process os/places os/machine os/toolchain nvidia/badge forge/spec forge/parts forge/codegen forge/script forge/blocks forge/way forge/store model/padkey model/caps model/capswords model/catalog model/factoryfilter model/plan model/graph model/meter model/history gst/base gst/value gst/unseen gst/pipeline gst/parse gst/registry
          gst/pretend engine/api engine/policy engine/metrics engine/verdict engine/local engine/supervisor doc/conffile doc/launchtext doc/importing doc/templates doc/projectfile doc/planning doc/editrules doc/editops doc/session doc/validationschedule doc/library doc/environment doc/support doc/trend doc/backups doc/versions doc/timeline doc/hotexit doc/diagram doc/arrangement doc/view wire ai/bridge ai/transport ai/audit ai/clients ship/manifest ship/module ship/package forge/workshop forge/draft forge/trial ai/tools gates/gps-run gates/gps-update gates/gps-inspect gates/gps-monitor gates/gps-import gates/gps-element gates/gps-ship gates/gps-mcp gates/gps-doc gates/gps-doctor gates/gps-project gates/gps-engine-worker gates/gstgpsconf)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${m}/CMakeLists.txt)
        add_subdirectory(${m})
    endif()
endforeach()
if(Qt6_FOUND)
    foreach(m qtui ui/codeview ui/blocksview ui/definitionform ui/trialview ui/elementstudio ui/canvas ui/drawer ui/panes ui/topbar ui/sidebar ui/history ui/explorer ui/palette ui/fileflow ui/disknotice ui/runflow ui/exportflow ui/elementflow ui/document ui/aiguest ui/settings ui/window gates/gstpipestudio)
        add_subdirectory(${m})
    endforeach()
    add_subdirectory(packaging)  # the .deb (scripts/make_deb.sh)
endif()

gps_write_module_map()

add_test(NAME architecture.uses COMMAND python3 ${GPS_V3_ROOT}/scripts/check_uses.py ${GPS_V3_ROOT})
add_test(NAME architecture.uses_test COMMAND python3 ${GPS_V3_ROOT}/scripts/tests/check_uses_test.py)
set_tests_properties(architecture.uses architecture.uses_test PROPERTIES LABELS architecture)
