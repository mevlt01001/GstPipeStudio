gps_module(ui.runflow SOURCES runflow.cc MOC runflow.h
           DEPS ui.boxart ui.canvas ui.drawing ui.panes qtui doc.pace doc.problems doc.session doc.standing doc.validationschedule doc.trend doc.view engine.api model.capswords model.catalog model.graph model.plan os.clock
           LIBS Qt6::Widgets)
