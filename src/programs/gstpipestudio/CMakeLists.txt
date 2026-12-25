gps_program(programs.gstpipestudio gstpipestudio SOURCES main.cc
            DEPS ui.window qtui commands ai.handoff doc.environment doc.known doc.support engine.supervisor forge.store model.catalog gst.base os.cli os.files os.machine os.places
            LIBS Qt6::Widgets)
add_dependencies(gstpipestudio gps-engine-worker gpspackage gps_element_sdk_plugin)  # what it runs, exports, extends with

gps_script_test(programs.gstpipestudio ai_window_test ARGS ${GPS_BIN})
