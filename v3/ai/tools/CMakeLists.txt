gps_module(ai.tools SOURCES catalog.cpp manual.cpp pipeline.cpp playing.cpp server.cpp tools.cpp
           DEPS ai.audit ai.transport doc.editrules doc.importing doc.session engine.api engine.policy json model.catalog model.graph
                model.padkey model.plan wire)
gps_test(ai.tools tools_test tests/tools_test.cpp)
