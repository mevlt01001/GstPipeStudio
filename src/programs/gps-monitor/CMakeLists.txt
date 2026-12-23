gps_program(gates.gps-monitor gps-monitor SOURCES main.cc
            DEPS doc.planning model.plan engine.api engine.local engine.policy forge.store gst.base os.cli os.places os.files wire)

# Acceptance: v2's own CLI test, unchanged (strict: its failed checks count); then what v2 left untested.
add_test(NAME gates.gps-monitor.cli_monitor
         COMMAND python3 ${GPS_V3_ROOT}/testing/strict_clitest.py ${GPS_REPO_ROOT}/tests/cli/cli_monitor_test.py
                 ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
add_test(NAME gates.gps-monitor.cli_extra
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_monitor_extra_test.py $<TARGET_FILE:gps-monitor>)
set_tests_properties(gates.gps-monitor.cli_monitor gates.gps-monitor.cli_extra PROPERTIES LABELS gates.gps-monitor TIMEOUT 120)
# Nobody's own elements and templates: not those of who runs the tests.
set_property(TEST gates.gps-monitor.cli_monitor gates.gps-monitor.cli_extra
             PROPERTY ENVIRONMENT GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody)
