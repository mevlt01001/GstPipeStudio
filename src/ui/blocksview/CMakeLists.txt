gps_module(ui.blocksview SOURCES blockart.cc blocksview.cc blockpalette.cc MOC blocksview.h blockpalette.h
           DEPS qtui forge.blocks json LIBS Qt6::Widgets)
gps_test(ui.blocksview blocksview_test tests/blocksview_test.cc DEPS forge.script forge.spec LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
