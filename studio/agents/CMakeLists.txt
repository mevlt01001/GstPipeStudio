# AI agents driving the studio over MCP: the server (the node's own code) with its tools, the bridge that lets an
# external gps-mcp drive the window's front document, and registering gps-mcp with AI clients.
add_subdirectory(base)
add_subdirectory(tools)
add_subdirectory(bridge)
add_subdirectory(clients)

gps_component(gps_studio_agents QT DEPS gps_studio_agents_base_toolhelpers gps_studio_agents_base_contracts gps_studio_documents_document gps_studio_agents_tools gps_studio_base_mcpaudit gps_studio gps_studio_agents_base_registry Qt6::Gui Qt6::Network)
