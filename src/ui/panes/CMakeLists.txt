gps_module(ui.panes SOURCES problemspane.cc logpane.cc livepane.cc MOC problemspane.h logpane.h livepane.h
           DEPS qtui ui.chart ui.look doc.problems doc.remedy doc.standing doc.trend engine.api engine.explain LIBS Qt6::Widgets)
gps_test(ui.panes panes_test tests/panes_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
