gps_module(doc.editops SOURCES editops.cc
           DEPS calls doc.conffile doc.editrules doc.importing doc.remedy doc.templates engine.api
                engine.policy json model.graph model.padkey model.plan)
gps_test(doc.editops editops_test tests/editops_test.cc
         DEPS calls doc.templates engine.api json model.graph)
