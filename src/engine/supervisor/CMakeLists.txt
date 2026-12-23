gps_module(engine.supervisor SOURCES supervisor.cc worker.cc DEPS engine.api engine.policy model.caps model.catalog model.plan os.clock os.files os.process wire)
gps_test(engine.supervisor supervisor_test tests/supervisor_test.cc LIBS PkgConfig::GST ENV GPS_ENGINE_WORKER=${CMAKE_BINARY_DIR}/bin/gps-engine-worker
         GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
add_dependencies(supervisor_test gps-engine-worker gpstestsound gpstestunresolved gpstestcrash)
set_tests_properties(engine.supervisor.supervisor_test PROPERTIES TIMEOUT 180)
