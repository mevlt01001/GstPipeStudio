gps_module(ui.runflow SOURCES runflow.cc MOC runflow.h
           DEPS ui.canvas ui.panes qtui doc.session doc.validationschedule doc.trend engine.api model.graph model.plan os.clock
           LIBS Qt6::Widgets)
