gps_module(ui.document SOURCES document.cc MOC document.h
           DEPS ui.canvas ui.drawer ui.panes ui.disknotice ui.fileflow ui.runflow ui.exportflow qtui commands doc.arrangement doc.backups doc.conffile doc.diagram doc.hotexit doc.session doc.view
                doc.editrules doc.library engine.api forge.trial layoutengine os.clock model.capswords model.graph model.padkey
           LIBS Qt6::Widgets)
