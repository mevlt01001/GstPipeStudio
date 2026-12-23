gps_program(programs.gps-ship gps-ship SOURCES main.cc
            DEPS doc.planning engine.supervisor forge.store gst.base model.plan os.cli os.files os.places
                 ship.package wire)
add_dependencies(gps-ship gps-engine-worker gpspackage)

gps_script_test(programs.gps-ship cli_ship_test TIMEOUT 300 ARGS ${GPS_BIN})
