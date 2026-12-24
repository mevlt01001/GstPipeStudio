gps_module(doc.examples SOURCES examples.cc DEPS os.files)
gps_test(doc.examples examples_test tests/examples_test.cc)
target_compile_definitions(examples_test PRIVATE GPS_REPO_ROOT="${GPS_REPO_ROOT}")
