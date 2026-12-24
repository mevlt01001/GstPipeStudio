gps_program(programs.gps-import gps-import SOURCES main.cc
            DEPS doc.conffile doc.importing engine.local engine.policy forge.store gst.base gst.parse model.graph model.plan os.cli os.packages os.places os.files wire)

gps_script_test(programs.gps-import cli_import_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
gps_script_test(programs.gps-import cli_import_extra_test ARGS ${GPS_BIN})
