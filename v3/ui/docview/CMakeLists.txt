gps_module(ui.docview SOURCES docview.cc
           DEPS ui.canvas ui.drawer doc.session doc.library doc.editrules doc.templates model.graph model.catalog
                model.padkey
           LIBS Qt6::Widgets)
