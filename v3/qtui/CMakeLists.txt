gps_module(qtui SOURCES theme.cc background.cc prompt.cc splitter.cc frame.cc dragged.cc rows.cc LIBS Qt6::Widgets)
gps_test(qtui theme_test tests/theme_test.cc ENV QT_QPA_PLATFORM=offscreen)
gps_test(qtui background_test tests/background_test.cc)
gps_test(qtui splitter_test tests/splitter_test.cc ENV QT_QPA_PLATFORM=offscreen)
