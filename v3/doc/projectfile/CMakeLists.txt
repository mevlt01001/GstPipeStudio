gps_module(doc.projectfile SOURCES projectfile.cc DEPS doc.conffile doc.templates model.graph os.files)
gps_test(doc.projectfile projectfile_test tests/projectfile_test.cc)
