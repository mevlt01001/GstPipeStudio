gps_module(ui.elementlist SOURCES elementlist.cc MOC elementlist.h
           DEPS qtui ui.look model.factoryfilter model.kind model.stock LIBS Qt6::Widgets)
gps_test(ui.elementlist elementlist_test tests/elementlist_test.cc DEPS model.catalog LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
