gps_program(gates.gstpipestudio gstpipestudio SOURCES main.cc
            DEPS ui.window qtui doc.environment engine.supervisor forge.store model.catalog gst.base os.files os.places
            LIBS Qt6::Widgets)
add_dependencies(gstpipestudio gps-engine-worker gpspackage gps_element_sdk_plugin)  # what it runs, exports, extends with
