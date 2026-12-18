gps_module(ui.window SOURCES window.cc MOC window.h
           DEPS ui.canvas ui.drawer ui.panes ui.docview ui.fileflow ui.runflow ui.exportflow qtui commands doc.session doc.editrules
                doc.templates doc.library doc.environment engine.api model.graph model.catalog model.padkey
           LIBS Qt6::Widgets)
gps_test(ui.window window_test tests/window_test.cc DEPS model.plan os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
# With the real engine (its worker program) on one of the examples.
gps_test(ui.window gui_smoke tests/gui_smoke.cc DEPS engine.supervisor gst.base os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots GPS_WORKER=${CMAKE_BINARY_DIR}/bin/gps-engine-worker GPS_KIT=${CMAKE_BINARY_DIR}/kit
             GPS_EXAMPLE=${GPS_REPO_ROOT}/examples/monitoring/01-live-baseline.conf)
add_dependencies(gui_smoke gps-engine-worker gpspackage)  # the kit
