gps_module(qtui SOURCES theme.cc background.cc prompt.cc LIBS Qt6::Widgets)
gps_test(qtui theme_test tests/theme_test.cc ENV QT_QPA_PLATFORM=offscreen)
gps_test(qtui background_test tests/background_test.cc)
