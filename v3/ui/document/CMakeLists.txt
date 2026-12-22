gps_module(ui.document SOURCES document.cc MOC document.h
           DEPS ui.canvas ui.drawer ui.panes ui.fileflow ui.runflow ui.exportflow qtui commands doc.backups doc.hotexit doc.session doc.view
                doc.editrules doc.library engine.api forge.trial os.clock model.graph model.padkey
           LIBS Qt6::Widgets)
