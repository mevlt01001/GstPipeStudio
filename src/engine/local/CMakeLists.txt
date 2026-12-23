gps_module(engine.local SOURCES local.cc DEPS engine.api engine.metrics engine.policy engine.verdict gst.parse gst.pipeline gst.pretend gst.registry gst.unseen gst.value model.caps model.catalog model.plan model.padkey os.clock)
gps_test(engine.local local_test tests/local_test.cc DEPS os.files LIBS PkgConfig::GST ENV GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
add_dependencies(local_test gpstestsound)
gps_test(engine.local validate_test tests/validate_test.cc LIBS PkgConfig::GST ENV GPS_FIXTURES=${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
