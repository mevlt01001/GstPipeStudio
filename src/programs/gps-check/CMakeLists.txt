gps_program(gates.gps-update gps-update SOURCES main.cc
            DEPS doc.planning model.plan engine.api engine.local engine.policy forge.store gst.base os.cli os.places os.files wire)

# Acceptance: v2's own CLI test, unchanged; it also starts gps-run from the same folder (its SIGTERM case).
add_test(NAME gates.gps-update.cli_update
         COMMAND python3 ${GPS_REPO_ROOT}/tests/cli/cli_update_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
set_tests_properties(gates.gps-update.cli_update PROPERTIES LABELS gates.gps-update TIMEOUT 180)
# Nobody's own elements and templates: not those of who runs the tests.
set_property(TEST gates.gps-update.cli_update
             PROPERTY ENVIRONMENT GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody)
