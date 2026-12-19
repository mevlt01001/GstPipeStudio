gps_module(ui.document SOURCES document.cc MOC document.h
           DEPS ui.canvas ui.panes ui.docview ui.fileflow ui.runflow ui.exportflow ui.hotexit qtui commands doc.backups doc.session
                doc.editrules doc.library engine.api model.graph model.padkey
           LIBS Qt6::Widgets)
