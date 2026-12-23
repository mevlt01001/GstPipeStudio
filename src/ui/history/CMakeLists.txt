gps_module(ui.history SOURCES history.cc MOC history.h DEPS qtui doc.timeline doc.versions LIBS Qt6::Widgets)
gps_test(ui.history historypane_test tests/historypane_test.cc DEPS os.files LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
