gps_module(doc.planning SOURCES planning.cpp DEPS doc.conffile doc.templates model.graph model.plan os.files)
gps_test(doc.planning planning_test tests/planning_test.cpp)
