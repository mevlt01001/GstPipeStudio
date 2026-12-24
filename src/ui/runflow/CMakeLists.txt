gps_module(ui.runflow SOURCES runflow.cc MOC runflow.h
           DEPS ui.boxart ui.canvas ui.drawing ui.panes qtui doc.pace doc.problems doc.remedy doc.session doc.standing doc.validationschedule doc.trend doc.view engine.api engine.explain model.capswords model.catalog model.graph model.padkey model.plan os.clock
           LIBS Qt6::Widgets)
