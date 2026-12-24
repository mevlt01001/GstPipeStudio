gps_module(ui.window SOURCES window.cc MOC window.h
           DEPS ui.aiguest ui.document ui.explorer ui.history ui.sidebar ui.topbar ui.palette ui.canvas ui.drawer ui.fileflow ui.exportflow ui.elementflow ui.elementstudio ui.panes ui.settings ui.help qtui commands forge.store forge.trial forge.workshop doc.backups doc.session doc.library doc.templates
                doc.environment doc.support engine.api model.catalog model.padkey os.toolchain
           LIBS Qt6::Widgets)
gps_test(ui.window window_test tests/window_test.cc DEPS ai.bridge ui.settings ui.disknotice ui.explorer ui.history ui.sidebar doc.projectfile doc.versions ui.topbar ui.palette doc.backups forge.trial forge.workshop ui.panes ui.elementstudio ui.codeview model.graph model.padkey model.plan os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
# With the real engine (its worker program) on one of the examples.
gps_test(ui.window gui_smoke tests/gui_smoke.cc DEPS forge.store ui.blocksview ui.codeview ui.elementstudio ui.trialview model.catalog ui.panes engine.supervisor gst.base os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots GPS_WORKER=${CMAKE_BINARY_DIR}/bin/gps-engine-worker GPS_KIT=${CMAKE_BINARY_DIR}/kit GPS_SDK=${CMAKE_BINARY_DIR}/sdk
             GPS_EXAMPLE=${GPS_REPO_ROOT}/examples/monitoring/01-live-baseline.conf)
add_dependencies(gui_smoke gps-engine-worker gpspackage gps_element_sdk_plugin)  # the kit
