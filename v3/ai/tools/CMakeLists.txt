gps_module(ai.tools SOURCES catalog.cpp guides.cpp library.cpp manual.cpp package.cpp pipeline.cpp playing.cpp server.cpp tools.cpp workshop.cpp
           DEPS ai.audit ai.transport doc.editrules doc.importing doc.session engine.api engine.policy forge.spec
                forge.workshop json model.catalog model.graph
                model.padkey model.plan ship.package wire)
gps_test(ai.tools tools_test tests/tools_test.cpp)
