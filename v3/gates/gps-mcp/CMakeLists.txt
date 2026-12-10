gps_program(gates.gps-mcp gps-mcp SOURCES main.cpp
            DEPS ai.audit ai.tools ai.transport doc.session engine.supervisor forge.store gst.base os.cli os.places)
target_compile_definitions(gps-mcp PRIVATE GPS_VERSION="${PROJECT_VERSION}")
add_dependencies(gps-mcp gps-engine-worker)

# Acceptance: v2's own CLI test but for what v3 changed on purpose (docs/v3/step6-studio-mcp.md §1.1); then building pipelines.
add_test(NAME gates.gps-mcp.cli_mcp COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_mcp_test.py ${CMAKE_BINARY_DIR}/bin)
add_test(NAME gates.gps-mcp.cli_mcp_pipeline
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_mcp_pipeline_test.py ${CMAKE_BINARY_DIR}/bin)
set_tests_properties(gates.gps-mcp.cli_mcp gates.gps-mcp.cli_mcp_pipeline PROPERTIES LABELS gates.gps-mcp TIMEOUT 120)
