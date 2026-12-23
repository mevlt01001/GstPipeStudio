gps_module(doc.timeline SOURCES timeline.cc DEPS doc.conffile doc.versions model.graph model.padkey os.files)
gps_test(doc.timeline timeline_test tests/timeline_test.cc DEPS doc.conffile doc.versions model.graph os.files)
