gps_program(gates.gps-element gps-element SOURCES main.cc
            DEPS engine.api engine.supervisor forge.spec forge.store forge.trial forge.workshop os.cli os.files os.places wire)
add_dependencies(gps-element gps-engine-worker gps_element_sdk_plugin)

add_test(NAME gates.gps-element.cli_element
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_element_test.py ${CMAKE_BINARY_DIR}/bin ${CMAKE_BINARY_DIR}/testing)
set_tests_properties(gates.gps-element.cli_element PROPERTIES LABELS gates.gps-element TIMEOUT 300)
# An element of one's own in every program that knows elements; and every program's --help.
add_dependencies(gps-element gpspackage)
add_test(NAME gates.gps-element.cli_own COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_own_test.py ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(gates.gps-element.cli_own PROPERTIES LABELS gates.gps-element TIMEOUT 200)
