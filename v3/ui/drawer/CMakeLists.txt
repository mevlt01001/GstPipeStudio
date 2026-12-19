gps_module(ui.drawer SOURCES elementlist.cc propertyform.cc MOC elementlist.h propertyform.h
           DEPS qtui model.catalog model.factoryfilter LIBS Qt6::Widgets)
gps_test(ui.drawer drawer_test tests/drawer_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
