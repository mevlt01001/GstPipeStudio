gps_program(programs.gps-import gps-import SOURCES main.cc
            DEPS doc.conffile doc.importing doc.launchtext doc.sharelink doc.versions engine.api engine.local engine.policy forge.store gst.base gst.registry model.graph model.plan os.cli os.places os.files wire)

gps_script_test(programs.gps-import cli_import_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
gps_script_test(programs.gps-import cli_import_extra_test ARGS ${GPS_BIN})
gps_script_test(programs.gps-import cli_import_pairs_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
