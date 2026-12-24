gps_module(doc.environment SOURCES environment.cc DEPS model.catalog os.packages os.toolchain)
gps_test(doc.environment environment_test tests/environment_test.cc)
