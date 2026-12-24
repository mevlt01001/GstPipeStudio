gps_module(ui.menus SOURCES menus.cc MOC menus.h DEPS qtui commands LIBS Qt6::Widgets)
gps_test(ui.menus menus_test tests/menus_test.cc ENV QT_QPA_PLATFORM=offscreen)
