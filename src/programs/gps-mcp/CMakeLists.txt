gps_program(programs.gps-mcp gps-mcp SOURCES main.cc
            DEPS ai.audit ai.clients ai.tools ai.transport doc.session engine.supervisor forge.store forge.workshop gst.base json os.cli os.files
                 os.places)
target_compile_definitions(gps-mcp PRIVATE GPS_VERSION="${PROJECT_VERSION}")
add_dependencies(gps-mcp gps-engine-worker gps_element_sdk_plugin gpspackage)
# The AI clients' skills, beside the programs as they are installed.
add_custom_target(gps_agent_plugin ALL COMMAND ${CMAKE_COMMAND} -E copy_directory ${GPS_REPO_ROOT}/agent_plugin/gstpipestudio
                  ${CMAKE_BINARY_DIR}/agent_plugin/gstpipestudio)

gps_script_test(programs.gps-mcp cli_mcp_test TIMEOUT 300 ARGS ${GPS_BIN})
gps_script_test(programs.gps-mcp cli_mcp_pipeline_test TIMEOUT 300 ARGS ${GPS_BIN})
gps_script_test(programs.gps-mcp cli_mcp_build_test TIMEOUT 300 ARGS ${GPS_BIN})
