gps_program(gates.gps-ship gps-ship SOURCES main.cc
            DEPS doc.planning engine.supervisor forge.store gst.base model.plan os.cli os.files os.places
                 ship.package wire)
add_dependencies(gps-ship gps-engine-worker gpspackage)
add_test(NAME gates.gps-ship.cli_ship
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_ship_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT})
set_tests_properties(gates.gps-ship.cli_ship PROPERTIES LABELS gates.gps-ship TIMEOUT 300)
# Nobody's own elements and templates: not those of who runs the tests.
set_property(TEST gates.gps-ship.cli_ship
             PROPERTY ENVIRONMENT GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody)
