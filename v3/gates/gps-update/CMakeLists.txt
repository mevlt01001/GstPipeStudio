gps_program(gates.gps-update gps-update SOURCES main.cpp
            DEPS doc.planning model.plan engine.api engine.local engine.policy gst.base os.cli os.files wire)

# Acceptance: v2's own CLI test, unchanged; it also starts gps-run from the same folder (its SIGTERM case).
add_test(NAME gates.gps-update.cli_update
         COMMAND python3 ${GPS_REPO_ROOT}/tests/cli/cli_update_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
set_tests_properties(gates.gps-update.cli_update PROPERTIES LABELS gates.gps-update TIMEOUT 180)
