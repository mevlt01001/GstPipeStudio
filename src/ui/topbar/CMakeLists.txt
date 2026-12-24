gps_module(ui.topbar SOURCES topbar.cc MOC topbar.h DEPS qtui ui.look doc.standing LIBS Qt6::Widgets)
gps_test(ui.topbar topbar_test tests/topbar_test.cc LIBS Qt6::Widgets ENV QT_QPA_PLATFORM=offscreen)
