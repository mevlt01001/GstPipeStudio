gps_module(ui.canvas SOURCES canvas.cc MOC canvas.h DEPS doc.diagram qtui layoutengine nvidia.badge model.graph model.catalog model.padkey LIBS Qt6::Widgets)
gps_test(ui.canvas canvas_test tests/canvas_test.cc DEPS doc.diagram layoutengine qtui LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
