gps_program(programs.gps-engine-worker gps-engine-worker SOURCES main.cc DEPS engine.api engine.local engine.policy gst.base os.cli wire)
gps_script_test(programs.gps-engine-worker cli_worker_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
