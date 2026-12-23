gps_module(ui.definitionform SOURCES definitionform.cc MOC definitionform.h DEPS forge.spec LIBS Qt6::Widgets)
gps_test(ui.definitionform definitionform_test tests/definitionform_test.cc DEPS qtui LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
