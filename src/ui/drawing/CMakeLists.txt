gps_module(ui.drawing SOURCES drawing.cc
           DEPS ui.boxart ui.linkart ui.look doc.arrangement doc.diagram doc.pace layoutengine model.graph model.catalog model.kind model.padkey nvidia.badge qtui routing
           LIBS Qt6::Widgets)
