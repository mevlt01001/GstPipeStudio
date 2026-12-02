gps_component(gps_app_mcp_mcpclientinstaller QT DEPS Qt6::Gui Qt6::Network)
target_compile_definitions(gps_app_mcp_mcpclientinstaller PRIVATE
    GPS_AGENT_PLUGIN_DIR="${GPS_ROOT}/agent_plugin/gstpipestudio")
