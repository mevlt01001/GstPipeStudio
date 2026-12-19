gps_module(ui.topbar SOURCES topbar.cc MOC topbar.h DEPS qtui commands LIBS Qt6::Widgets)
gps_test(ui.topbar topbar_test tests/topbar_test.cc LIBS Qt6::Widgets ENV QT_QPA_PLATFORM=offscreen)
