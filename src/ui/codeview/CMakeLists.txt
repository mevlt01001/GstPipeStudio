gps_module(ui.codeview SOURCES codeview.cc MOC codeview.h DEPS qtui LIBS Qt6::Widgets)
gps_test(ui.codeview codeview_test tests/codeview_test.cc LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
