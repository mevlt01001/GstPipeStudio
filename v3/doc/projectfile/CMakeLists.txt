gps_module(doc.projectfile SOURCES projectfile.cc DEPS doc.templates doc.versions model.graph os.files)
gps_test(doc.projectfile projectfile_test tests/projectfile_test.cc DEPS doc.versions)
