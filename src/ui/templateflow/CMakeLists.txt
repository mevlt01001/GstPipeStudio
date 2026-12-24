gps_module(ui.templateflow SOURCES templateflow.cc MOC templateflow.h DEPS qtui doc.templates os.files LIBS Qt6::Widgets)
gps_test(ui.templateflow templateflow_test tests/templateflow_test.cc DEPS model.graph LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
