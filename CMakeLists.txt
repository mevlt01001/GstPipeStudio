cmake_minimum_required(VERSION 3.16)
set(GPS_VERSION 0.1.0 CACHE STRING "Version of the programs and of the package")
project(gstpipestudio VERSION ${GPS_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-Wall -Wextra)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

option(GPS_SANITIZERS "Enable address and undefined behaviour sanitizers" OFF)
if(GPS_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

set(GPS_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
enable_testing()
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(GpsTesting)
include(GpsComponents)

include(GNUInstallDirs)
set(GPS_PRIVATE_DIR lib/gstpipestudio)

# Pitchfork + Lakos physical dependency layers.
# GPS_DIRS / GPS_TEST_DIRS allow selective developer builds.
set(GPS_DIRS "pipeline;gstreamer;studio;gui;tests" CACHE STRING "Directories to build")
set(GPS_TEST_DIRS "core;unit;engine;cli;plugin;application;gui;sweep;deepstream" CACHE STRING "Test groups to build")
set(GPS_ELEMENT_SDK_BUILD_DIR "${CMAKE_BINARY_DIR}/sdk")

if("gui" IN_LIST GPS_DIRS OR ("tests" IN_LIST GPS_DIRS AND "gui" IN_LIST GPS_TEST_DIRS AND "gstreamer" IN_LIST GPS_DIRS))
    set(GPS_ELEM_INSTALL_DIR "${GPS_PRIVATE_DIR}/sdk")
    add_subdirectory(sdk/element sdk)
endif()
if("gui" IN_LIST GPS_DIRS OR ("tests" IN_LIST GPS_DIRS AND "gui" IN_LIST GPS_DIRS AND "gstreamer" IN_LIST GPS_DIRS) OR ("tests" IN_LIST GPS_DIRS AND "application" IN_LIST GPS_TEST_DIRS))
    set(GPS_RUNTIME_INSTALL_DIR "${GPS_PRIVATE_DIR}/runtime_sdk")
    set(GPS_RUNTIME_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(sdk/runtime runtime_sdk)
endif()

# What this build is (studio/buildinfo): its channel and revision.
set(GPS_BUILD_CHANNEL "Development" CACHE STRING "Application identity: Development or Release")
set_property(CACHE GPS_BUILD_CHANNEL PROPERTY STRINGS Development Release)
if(NOT GPS_BUILD_CHANNEL MATCHES "^(Development|Release)$")
    message(FATAL_ERROR "GPS_BUILD_CHANNEL must be Development or Release")
endif()
set(GPS_BUILD_REVISION "" CACHE STRING "Commit identity supplied by CI or container build")
set(GPS_REVISION "${GPS_BUILD_REVISION}")
if(NOT GPS_REVISION)
    execute_process(COMMAND git -c safe.directory=${GPS_ROOT} rev-parse --short HEAD
        WORKING_DIRECTORY ${GPS_ROOT} OUTPUT_VARIABLE GPS_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT GPS_REVISION)
    set(GPS_REVISION "unknown")
endif()

# The root's children, then its own code, then the tests (they look for the programs).
foreach(dir ${GPS_DIRS})
    if(dir STREQUAL "tests")
        continue()
    elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${dir}/CMakeLists.txt)
        add_subdirectory(${dir})
    else()
        message(FATAL_ERROR "Unknown GPS_DIRS entry: ${dir}")
    endif()
endforeach()

# The root's gates: one source per program, each made of the root's children only. The engine programs and the
# GStreamer plugin are made of gstreamer/; gps-mcp of the studio's agents.
if(TARGET gps_gstreamer)
    foreach(tool gps-inspect gps-update gps-run gps-monitor gps-import)
        add_executable(${tool} ${tool}.cpp)
        target_include_directories(${tool} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(${tool} PRIVATE gps_gstreamer gps_pipeline_conf gps_pipeline_wire)
        install(TARGETS ${tool} RUNTIME DESTINATION ${GPS_PRIVATE_DIR}/bin)
    endforeach()

    add_library(gstgpsconf MODULE gstgpsconf.cpp)
    target_link_libraries(gstgpsconf PRIVATE gps_gstreamer gps_pipeline_conf)
    target_compile_definitions(gstgpsconf PRIVATE GPS_VERSION="${PROJECT_VERSION}")
    set_target_properties(gstgpsconf PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/gstreamer-1.0)
    # GStreamer finds it there with no setting, when the prefix is /usr (lib/x86_64-linux-gnu or lib/aarch64-linux-gnu on Ubuntu)
    install(TARGETS gstgpsconf LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/gstreamer-1.0)
endif()

if(TARGET gps_application)
    find_package(Qt6 REQUIRED COMPONENTS Gui Network)
    add_executable(gps-mcp gps-mcp.cpp)
    target_include_directories(gps-mcp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(gps-mcp PRIVATE gps_application)
    target_compile_definitions(gps-mcp PRIVATE GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}"
        GPS_AGENT_PLUGIN_DIR="${GPS_ROOT}/agent_plugin/gstpipestudio")
    install(TARGETS gps-mcp RUNTIME DESTINATION ${GPS_PRIVATE_DIR}/bin)
    add_custom_target(install-mcp-clients
        COMMAND $<TARGET_FILE:gps-mcp> --install-client all
        DEPENDS gps-mcp
        COMMENT "Registering gps-mcp with detected AI clients")
endif()

# The studio program: the window and the studio put together (gstpipestudio.cpp, main.cpp), with what is installed
# beside it (assets/, packaging/).
if(TARGET gps_gui)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)

    add_executable(gstpipestudio main.cpp gstpipestudio.cpp)
    target_include_directories(gstpipestudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(gstpipestudio PRIVATE gps_gui)
    target_compile_definitions(gstpipestudio PRIVATE GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")
    install(TARGETS gstpipestudio RUNTIME DESTINATION ${GPS_PRIVATE_DIR}/bin)

    # The .deb carries its own Qt: the libraries and the plugins (xcb for a window, offscreen for tests) of the Qt it was built with,
    # found through the RPATH and a qt.conf next to the program. Off for a plain install on a machine that has Qt.
    option(GPS_BUNDLE_QT "Install the Qt libraries and plugins next to the app (for the .deb)" OFF)
    if(GPS_BUNDLE_QT)
        get_filename_component(GPS_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)
        install(DIRECTORY ${GPS_QT_PREFIX}/lib/ DESTINATION ${GPS_PRIVATE_DIR}/lib FILES_MATCHING PATTERN "libQt6*.so.*"
                PATTERN cmake EXCLUDE PATTERN pkgconfig EXCLUDE PATTERN metatypes EXCLUDE)
        install(DIRECTORY ${GPS_QT_PREFIX}/plugins/ DESTINATION ${GPS_PRIVATE_DIR}/plugins)
        file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/qt.conf "[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\n")
        install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qt.conf DESTINATION ${GPS_PRIVATE_DIR}/bin)
        foreach(program gstpipestudio gps-mcp)
            set_target_properties(${program} PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
            target_link_options(${program} PRIVATE LINKER:--disable-new-dtags)
        endforeach()
    endif()

    add_subdirectory(packaging)
endif()

if("tests" IN_LIST GPS_DIRS)
    add_subdirectory(tests)
endif()

# The root of the component tree (docs/architecture/components.md): gps is the whole of this repository's libraries.
set(GPS_ROOT_CHILDREN "")
foreach(child gps_pipeline gps_element_sdk gps_runtime_sdk gps_gstreamer gps_application gps_gui)
    if(TARGET ${child})
        list(APPEND GPS_ROOT_CHILDREN ${child})
    endif()
endforeach()
gps_node(gps ${GPS_ROOT_CHILDREN})

# Mechanical AIDD governance and Lakos DAG fitness checks.
find_program(GPS_PYTHON python3)
if(GPS_PYTHON)
    add_test(NAME governance.agents COMMAND ${GPS_PYTHON} ${GPS_ROOT}/scripts/check_agents_governance.py)
    set_tests_properties(governance.agents PROPERTIES LABELS governance TIMEOUT 30)
    add_test(NAME governance.architecture COMMAND ${GPS_PYTHON} ${GPS_ROOT}/scripts/check_architecture.py)
    set_tests_properties(governance.architecture PROPERTIES LABELS governance TIMEOUT 30)
endif()

# The .deb: cpack -G DEB (scripts/make_deb.sh runs it).
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME gstpipestudio)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "mevlt01001 <mevlutbasaran01@gmail.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL https://github.com/mevlt01001/GstPipeStudio)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Build GStreamer and DeepStream pipelines by clicking")
set(CPACK_PACKAGE_DESCRIPTION "GstPipeStudio builds a GStreamer or DeepStream pipeline by clicking and saves it as a .conf file.\n gps-run runs the file, and the gpsconf plugin runs it as an element inside gst-launch.")
set(CPACK_DEBIAN_PACKAGE_SECTION video)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "gstreamer1.0-plugins-good")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-libav")
include(CPack)
