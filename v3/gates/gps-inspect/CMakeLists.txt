gps_program(gates.gps-inspect gps-inspect SOURCES main.cc DEPS engine.api engine.local gst.base model.factoryfilter os.cli wire)

# Acceptance: v2's own CLI test, unchanged.
add_test(NAME gates.gps-inspect.cli_inspect
         COMMAND python3 ${GPS_REPO_ROOT}/tests/cli/cli_inspect_test.py ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
set_tests_properties(gates.gps-inspect.cli_inspect PROPERTIES LABELS gates.gps-inspect TIMEOUT 180)
