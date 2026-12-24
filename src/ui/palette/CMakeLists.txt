gps_module(ui.palette SOURCES palette.cc MOC palette.h DEPS ui.look qtui model.stock search LIBS Qt6::Widgets)
gps_test(ui.palette palette_test tests/palette_test.cc DEPS model.kind LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
