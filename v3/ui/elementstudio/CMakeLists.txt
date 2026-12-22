gps_module(ui.elementstudio SOURCES wayview.cc partsview.cc elementstudio.cc MOC wayview.h partsview.h elementstudio.h
           DEPS ui.codeview ui.blocksview ui.definitionform ui.panes ui.trialview qtui forge.blocks forge.draft forge.parts forge.script forge.spec forge.store
                forge.trial forge.way forge.workshop json wire
           LIBS Qt6::Widgets)
gps_test(ui.elementstudio elementstudio_test tests/elementstudio_test.cc DEPS engine.api os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots GPS_SDK=${CMAKE_BINARY_DIR}/sdk)
add_dependencies(elementstudio_test gps_element_sdk_plugin)
