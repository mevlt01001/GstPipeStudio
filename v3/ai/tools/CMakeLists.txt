gps_module(ai.tools SOURCES catalog.cc guides.cc library.cc manual.cc package.cc pipeline.cc playing.cc server.cc tools.cc workshop.cc
           DEPS ai.audit ai.transport doc.editrules doc.importing doc.session engine.api engine.policy forge.spec
                forge.workshop json model.catalog model.graph
                model.padkey model.plan ship.package wire)
gps_test(ai.tools tools_test tests/tools_test.cc)
