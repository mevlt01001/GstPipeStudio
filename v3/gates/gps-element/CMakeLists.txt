gps_program(gates.gps-element gps-element SOURCES main.cpp
            DEPS engine.supervisor forge.spec forge.store forge.workshop os.cli os.files wire)
add_dependencies(gps-element gps-engine-worker)

add_test(NAME gates.gps-element.cli_element
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_element_test.py ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(gates.gps-element.cli_element PROPERTIES LABELS gates.gps-element TIMEOUT 120)
