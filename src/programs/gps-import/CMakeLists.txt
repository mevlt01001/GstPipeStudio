gps_program(gates.gps-import gps-import SOURCES main.cc
            DEPS doc.conffile doc.importing engine.local engine.policy forge.store gst.base model.graph model.plan os.cli os.places os.files wire)

# Acceptance: v2's own CLI test, unchanged (strict: its failed checks count); then what v2 left untested.
add_test(NAME gates.gps-import.cli_import
         COMMAND python3 ${GPS_V3_ROOT}/testing/strict_clitest.py ${GPS_REPO_ROOT}/tests/cli/cli_import_test.py
                 ${CMAKE_BINARY_DIR}/bin ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
add_test(NAME gates.gps-import.cli_extra
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_import_extra_test.py ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(gates.gps-import.cli_import gates.gps-import.cli_extra PROPERTIES LABELS gates.gps-import TIMEOUT 120)
# Nobody's own elements and templates: not those of who runs the tests.
set_property(TEST gates.gps-import.cli_import gates.gps-import.cli_extra
             PROPERTY ENVIRONMENT GPS_USER_DIR=${CMAKE_BINARY_DIR}/nobody)
