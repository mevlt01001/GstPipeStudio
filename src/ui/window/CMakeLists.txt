gps_module(ui.window SOURCES window.cc MOC window.h
           DEPS ui.activity ui.askflow ui.templateflow ui.aiguest ui.document ui.drawing ui.editflow ui.explorer ui.history ui.inspector ui.menus ui.sidebar ui.tabs ui.topbar ui.canvas ui.dock ui.fileflow ui.finder ui.exportflow ui.elementflow ui.elementlist ui.elementstudio ui.panes ui.settings ui.help qtui commands forge.store forge.trial forge.workshop doc.backups doc.known doc.session doc.standing doc.library doc.panechoice
                doc.environment doc.support engine.api model.catalog model.padkey os.files os.toolchain ai.audit ai.handoff
           LIBS Qt6::Widgets)
gps_test(ui.window window_test tests/window_test.cc
         DEPS ai.audit ai.bridge doc.projectfile doc.sharelink doc.versions model.graph model.plan os.files ui.beginpage ui.codeview ui.disknotice ui.palette LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
# With the real engine (its worker program) on one of the examples.
gps_test(ui.window gui_smoke tests/gui_smoke.cc DEPS forge.store ui.blocksview ui.codeview ui.drawing ui.elementstudio ui.trialview model.catalog ui.panes engine.supervisor gst.base os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_WORKER=${CMAKE_BINARY_DIR}/bin/gps-engine-worker GPS_KIT=${CMAKE_BINARY_DIR}/kit GPS_SDK=${CMAKE_BINARY_DIR}/sdk
             GPS_EXAMPLE=${GPS_REPO_ROOT}/examples/monitoring/01-live-baseline.conf)
add_dependencies(gui_smoke gps-engine-worker gpspackage gps_element_sdk_plugin)  # the kit
