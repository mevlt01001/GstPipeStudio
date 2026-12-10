gps_module(ship.module SOURCES self.cpp live.cpp abi.cpp plugin.cpp
           DEPS engine.api engine.metrics engine.verdict gst.base gst.pipeline model.plan ship.manifest wire
           LIBS ${CMAKE_DL_LIBS})
target_include_directories(gps_ship_module PRIVATE ${GPS_REPO_ROOT}/sdk/runtime/include)  # abi.h, not its loader

# The kit: one folder with all that a package is built with, in <build>/kit, beside bin: where gps-ship looks for it.
set(kit ${CMAKE_BINARY_DIR}/kit)
gps_objects(objects ship.module)
add_library(gpspackage STATIC ${objects})
set_target_properties(gpspackage PROPERTIES LINKER_LANGUAGE CXX ARCHIVE_OUTPUT_DIRECTORY ${kit})
foreach(file module.h kit/exports.map kit/package.cmake)
    get_filename_component(name ${file} NAME)
    configure_file(${file} ${kit}/${name} COPYONLY)
endforeach()
foreach(file include/gps_runtime/abi.h include/gps_runtime/pipeline.hpp src/pipeline.cpp)
    configure_file(${GPS_REPO_ROOT}/sdk/runtime/${file} ${kit}/runtime/${file} COPYONLY)
endforeach()

# Packages written by hand, one source and one GPS_TEST_<name> each, in ${CMAKE_BINARY_DIR}/ship-tests.
foreach(name run filter missing refused fail late nofile bundled broken)
    string(TOUPPER ${name} upper)
    add_library(gpspkg${name} MODULE tests/package.cpp)
    target_compile_definitions(gpspkg${name} PRIVATE GPS_TEST_${upper})
    target_link_libraries(gpspkg${name} PRIVATE gps_ship_module)
    target_link_options(gpspkg${name} PRIVATE -Wl,-z,nodelete -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/kit/exports.map)
    set_target_properties(gpspkg${name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ship-tests
                          LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/kit/exports.map)
    list(APPEND packages gpspkg${name})
endforeach()
add_custom_command(TARGET gpspkgbundled POST_BUILD
                   COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/ship-tests/plugins
                   COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:gpstestsound> ${CMAKE_BINARY_DIR}/ship-tests/plugins)
add_dependencies(gpspkgbundled gpstestsound)

# The host's side: sdk/runtime only.
add_executable(module_test tests/module_test.cpp)
target_link_libraries(module_test PRIVATE gps_runtime_sdk gps_testing)
add_dependencies(module_test ${packages})
add_test(NAME ship.module.module_test COMMAND module_test ${CMAKE_BINARY_DIR}/ship-tests)
add_test(NAME ship.module.element COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/element_test.py ${CMAKE_BINARY_DIR}/ship-tests ${GPS_REPO_ROOT})
set_tests_properties(ship.module.module_test ship.module.element PROPERTIES LABELS ship.module TIMEOUT 120)
