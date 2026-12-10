gps_program(gates.gps-ship gps-ship SOURCES main.cpp
            DEPS doc.planning engine.supervisor forge.spec forge.store gst.base model.plan os.cli os.files os.places os.toolchain ship.manifest
                 ship.package wire)
add_dependencies(gps-ship gps-engine-worker gpspackage)
add_test(NAME gates.gps-ship.cli_ship
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_ship_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT})
set_tests_properties(gates.gps-ship.cli_ship PROPERTIES LABELS gates.gps-ship TIMEOUT 300)
