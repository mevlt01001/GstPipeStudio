gps_program(programs.gps-run gps-run SOURCES main.cc
            DEPS doc.answer doc.planning model.plan engine.api engine.local engine.policy forge.store gst.base os.cli os.places os.files wire)

gps_script_test(programs.gps-run cli_run_test TIMEOUT 180 ARGS ${GPS_BIN} ${GPS_FIXTURES} ${CMAKE_BINARY_DIR}/testing)
add_dependencies(gps-run gpstestsound)
gps_script_test(programs.gps-run cli_extra_test ARGS $<TARGET_FILE:gps-run>)
gps_script_test(programs.gps-run cli_template_test ARGS ${GPS_BIN} ${CMAKE_BINARY_DIR}/plugins)
