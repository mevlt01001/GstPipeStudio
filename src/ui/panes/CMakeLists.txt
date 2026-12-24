gps_module(ui.panes SOURCES problemspane.cc logpane.cc livepane.cc MOC problemspane.h logpane.h livepane.h
           DEPS qtui ui.chart ui.look doc.pace doc.problems doc.standing doc.trend engine.api LIBS Qt6::Widgets)
gps_test(ui.panes panes_test tests/panes_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
