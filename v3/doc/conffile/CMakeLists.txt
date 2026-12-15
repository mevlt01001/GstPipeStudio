gps_module(doc.conffile SOURCES conffile.cc DEPS model.padkey model.graph)
gps_test(doc.conffile conffile_test tests/conffile_test.cc)
target_compile_definitions(conffile_test PRIVATE GPS_REPO_ROOT="${GPS_REPO_ROOT}")
