gps_module(ui.askflow SOURCES askflow.cc DEPS qtui ai.clients ai.handoff LIBS Qt6::Widgets)
gps_test(ui.askflow askflow_test tests/askflow_test.cc DEPS os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen LC_ALL=C.UTF-8)
