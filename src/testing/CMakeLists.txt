# Plugins for the engine's tests, in ${CMAKE_BINARY_DIR}/testing: a folder no plugin path names.
foreach(name sound unresolved crash two)
    add_library(gpstest${name} MODULE plugin.cc)
    gps_cxx(gpstest${name})
    target_compile_definitions(gpstest${name} PRIVATE GPS_TEST_NAME=gpstest${name})
    target_link_libraries(gpstest${name} PRIVATE PkgConfig::GST)
    set_target_properties(gpstest${name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/testing)
endforeach()
target_compile_definitions(gpstestunresolved PRIVATE GPS_TEST_UNRESOLVED)
target_compile_definitions(gpstestcrash PRIVATE GPS_TEST_CRASH)
target_compile_definitions(gpstesttwo PRIVATE GPS_TEST_TWO)
target_link_options(gpstestunresolved PRIVATE -Wl,-z,lazy)  # the loader alone would not miss the symbol
