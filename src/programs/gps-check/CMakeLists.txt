gps_program(programs.gps-check gps-check SOURCES main.cc
            DEPS doc.answer doc.planning model.plan engine.api engine.local engine.policy forge.store gst.base os.cli os.places os.files wire)

gps_script_test(programs.gps-check cli_check_test TIMEOUT 180 ARGS ${GPS_BIN} ${GPS_FIXTURES})  # starts gps-run too: its SIGTERM case
