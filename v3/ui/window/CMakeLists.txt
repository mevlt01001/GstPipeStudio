gps_module(ui.window SOURCES window.cc MOC window.h
           DEPS ui.canvas ui.drawer ui.panes qtui commands doc.session doc.editrules doc.importing doc.launchtext
                doc.templates doc.validationschedule doc.library doc.environment engine.api model.graph model.plan
                model.catalog model.padkey os.clock
           LIBS Qt6::Widgets)
gps_test(ui.window window_test tests/window_test.cc DEPS os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
