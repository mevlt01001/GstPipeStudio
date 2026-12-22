gps_program(gates.gstpipestudio gstpipestudio SOURCES main.cc
            DEPS ui.window qtui doc.environment engine.supervisor forge.store model.catalog gst.base os.files os.places
            LIBS Qt6::Widgets)
add_dependencies(gstpipestudio gps-engine-worker gpspackage gps_element_sdk_plugin)  # what it runs, exports, extends with

add_test(NAME gates.gstpipestudio.ai_window COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/ai_window_test.py ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(gates.gstpipestudio.ai_window PROPERTIES LABELS gates.gstpipestudio TIMEOUT 120)
