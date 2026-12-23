gps_program(gates.gps-inspect gps-inspect SOURCES main.cc DEPS engine.api engine.local forge.store gst.base model.factoryfilter os.cli os.places wire)

# Acceptance: v2's own CLI test, unchanged.
add_test(NAME gates.gps-inspect.cli_inspect
         COMMAND python3 ${GPS_REPO_ROOT}/tests/cli/cli_inspect_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
set_tests_properties(gates.gps-inspect.cli_inspect PROPERTIES LABELS gates.gps-inspect TIMEOUT 180)
# Nobody's own elements and templates: not those of who runs the tests.
set_property(TEST gates.gps-inspect.cli_inspect
             PROPERTY ENVIRONMENT GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody)
