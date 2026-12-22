gps_module(ui.trialview SOURCES trialview.cc MOC trialview.h DEPS forge.trial qtui LIBS Qt6::Widgets)
gps_test(ui.trialview trialview_test tests/trialview_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
