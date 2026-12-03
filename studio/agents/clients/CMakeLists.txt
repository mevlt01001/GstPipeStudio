gps_component(gps_studio_agents_clients QT DEPS Qt6::Gui Qt6::Network)
target_compile_definitions(gps_studio_agents_clients PRIVATE
    GPS_AGENT_PLUGIN_DIR="${GPS_ROOT}/agent_plugin/gstpipestudio")
