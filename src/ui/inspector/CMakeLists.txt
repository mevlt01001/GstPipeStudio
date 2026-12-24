gps_module(ui.inspector SOURCES inspector.cc field.cc MOC inspector.h field.h
           DEPS qtui ui.look doc.view model.capswords model.catalog model.everyday model.kind LIBS Qt6::Widgets)
gps_test(ui.inspector inspector_test tests/inspector_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
