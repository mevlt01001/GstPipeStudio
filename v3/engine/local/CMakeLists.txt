gps_module(engine.local SOURCES local.cpp DEPS engine.api engine.metrics engine.policy engine.verdict gst.parse gst.pipeline gst.registry gst.value model.caps model.catalog model.plan model.padkey)
gps_test(engine.local local_test tests/local_test.cpp LIBS PkgConfig::GST ENV GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
add_dependencies(local_test gpstestsound)
gps_test(engine.local validate_test tests/validate_test.cpp LIBS PkgConfig::GST ENV GPS_FIXTURES=${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
