gps_module(ui.document SOURCES document.cc MOC document.h
           DEPS ui.beginpage ui.canvas ui.drawing ui.findbar ui.stage ui.inspector ui.dock ui.panes ui.disknotice ui.editflow ui.fileflow ui.runflow ui.exportflow ui.shareflow qtui commands
                doc.arrangement doc.backups doc.known doc.diagram doc.editrules doc.hotexit doc.library doc.panechoice doc.remedy doc.session doc.standing doc.view
                engine.api forge.trial model.graph model.padkey os.clock
           LIBS Qt6::Widgets)
