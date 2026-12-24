gps_program(programs.gps-element gps-element SOURCES main.cc
            DEPS engine.api engine.supervisor forge.spec forge.store forge.trial forge.workshop gst.base os.cli os.files os.places wire)
add_dependencies(gps-element gps-engine-worker gps_element_sdk_plugin gpspackage)

gps_script_test(programs.gps-element cli_element_test TIMEOUT 300 ARGS ${GPS_BIN} ${CMAKE_BINARY_DIR}/testing)
# An element of one's own in every program that knows elements; and every program's --help.
gps_script_test(programs.gps-element cli_own_test TIMEOUT 200 ARGS ${GPS_BIN})
