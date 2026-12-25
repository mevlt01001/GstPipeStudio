gps_module(ai.tools SOURCES catalog.cc desk.cc guides.cc library.cc manual.cc package.cc pipeline.cc playing.cc server.cc tools.cc workshop.cc
           DEPS ai.audit ai.bridge ai.transport calls doc.conffile doc.editops doc.editrules doc.problems doc.remedy doc.session doc.templates doc.timeline engine.api engine.explain engine.policy forge.script forge.spec forge.store
                forge.trial forge.workshop json model.catalog model.factoryfilter model.graph
                model.padkey model.plan os.clock os.files ship.package wire)
gps_test(ai.tools tools_test tests/tools_test.cc)
