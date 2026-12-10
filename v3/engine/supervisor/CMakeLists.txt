gps_module(engine.supervisor SOURCES supervisor.cpp worker.cpp DEPS engine.api engine.policy os.files os.process wire)
gps_test(engine.supervisor supervisor_test tests/supervisor_test.cpp ENV GPS_ENGINE_WORKER=${CMAKE_BINARY_DIR}/bin/gps-engine-worker
         GPS_TEST_PLUGINS=${CMAKE_BINARY_DIR}/testing)
target_link_libraries(supervisor_test PRIVATE PkgConfig::GST)
add_dependencies(supervisor_test gps-engine-worker gpstestsound gpstestunresolved gpstestcrash)
set_tests_properties(engine.supervisor.supervisor_test PROPERTIES TIMEOUT 180)
