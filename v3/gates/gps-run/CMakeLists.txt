gps_program(gates.gps-run gps-run SOURCES main.cpp
            DEPS doc.conffile doc.planning model.graph model.plan engine.api engine.local engine.policy gst.base wire)

# Acceptance: v2's own CLI test, unchanged, against v3's gps-run; then what v2 left untested.
add_test(NAME gates.gps-run.cli_run
         COMMAND python3 ${GPS_REPO_ROOT}/tests/cli/cli_run_test.py $<TARGET_FILE_DIR:gps-run> ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
add_test(NAME gates.gps-run.cli_extra
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_extra_test.py $<TARGET_FILE:gps-run>)
set_tests_properties(gates.gps-run.cli_run gates.gps-run.cli_extra PROPERTIES LABELS gates.gps-run TIMEOUT 180)
