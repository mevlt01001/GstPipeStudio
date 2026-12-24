gps_module(ui.activity SOURCES activity.cc MOC activity.h DEPS qtui ai.audit LIBS Qt6::Widgets)
gps_test(ui.activity activitypane_test tests/activitypane_test.cc LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
