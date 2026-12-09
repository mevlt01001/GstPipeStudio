gps_plugin(gates.gstgpsconf gstgpsconf SOURCES plugin.cpp DEPS doc.conffile doc.planning gst.pipeline model.graph os.files)

# Acceptance: v2's own plugin test, unchanged (gst-inspect-1.0 and gst-launch-1.0 with GPS_PIPELINE_PATH).
add_test(NAME gates.gstgpsconf.plugin
         COMMAND python3 ${GPS_REPO_ROOT}/tests/plugin/plugin_test.py ${CMAKE_BINARY_DIR}/plugins ${GPS_REPO_ROOT}/tests/fixtures/make_fixtures.sh)
set_tests_properties(gates.gstgpsconf.plugin PROPERTIES LABELS gates.gstgpsconf TIMEOUT 300)
