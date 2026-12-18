gps_module(ui.panes SOURCES validationpane.cc logpane.cc metricspane.cc MOC validationpane.h logpane.h metricspane.h
           DEPS qtui doc.session doc.trend engine.api model.padkey LIBS Qt6::Widgets)
gps_test(ui.panes panes_test tests/panes_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
