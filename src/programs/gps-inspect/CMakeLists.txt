gps_program(programs.gps-inspect gps-inspect SOURCES main.cc DEPS engine.api engine.local forge.store gst.base gst.registry model.catalog model.everyday model.factoryfilter os.cli os.places wire)

gps_script_test(programs.gps-inspect cli_inspect_test TIMEOUT 180 ARGS ${GPS_BIN} ${GPS_FIXTURES})
