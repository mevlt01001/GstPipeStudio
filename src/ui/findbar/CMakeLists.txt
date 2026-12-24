gps_module(ui.findbar SOURCES findbar.cc MOC findbar.h DEPS qtui ui.canvas ui.drawing doc.lookup model.graph LIBS Qt6::Widgets)
gps_test(ui.findbar findbar_test tests/findbar_test.cc DEPS ui.canvas ui.drawing model.graph qtui LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
