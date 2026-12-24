gps_module(doc.session SOURCES session.cc DEPS doc.conffile doc.planning doc.projectfile doc.templates doc.versions engine.api engine.policy model.catalog model.graph model.history model.plan os.files)
gps_test(doc.session session_test tests/session_test.cc DEPS doc.projectfile doc.versions)
