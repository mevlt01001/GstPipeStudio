gps_module(ui.canvas SOURCES canvas.cc MOC canvas.h DEPS ui.drawing doc.arrangement doc.diagram model.graph model.padkey qtui routing sight LIBS Qt6::Widgets)
gps_test(ui.canvas canvas_test tests/canvas_test.cc DEPS ui.boxart ui.drawing doc.arrangement doc.diagram doc.pace layoutengine model.catalog model.graph model.kind model.padkey qtui LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)
