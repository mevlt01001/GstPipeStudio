gps_program(programs.gps-monitor gps-monitor SOURCES main.cc
            DEPS doc.answer doc.planning doc.trend model.plan engine.api engine.explain engine.local engine.policy forge.store gst.base os.cli os.clock os.places os.files wire)

gps_script_test(programs.gps-monitor cli_monitor_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
gps_script_test(programs.gps-monitor cli_monitor_extra_test ARGS $<TARGET_FILE:gps-monitor>)
