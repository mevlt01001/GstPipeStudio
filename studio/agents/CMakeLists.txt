# AI agents driving the studio over MCP: the server (the node's own code) with its tools, the bridge that lets an
# external gps-mcp drive the window's front document, and registering gps-mcp with AI clients.
add_subdirectory(tools)
add_subdirectory(bridge)
add_subdirectory(clients)

gps_component(gps_studio_agents QT DEPS gps_lib_mcphelpers gps_lib_mcptool gps_studio_documents_document gps_studio_agents_tools gps_studio_mcpaudit gps_studio gps_lib_registry Qt6::Gui Qt6::Network)
