# AI agents driving the studio over MCP: the server and the bridge that lets an external gps-mcp drive the window's
# front document (the node's own code), its tools, the audit of every request, and registering gps-mcp with AI clients.
add_subdirectory(audit)
add_subdirectory(tools)
add_subdirectory(clients)

gps_component(gps_studio_agents QT DEPS gps_lib_mcphelpers gps_lib_mcptool gps_studio_documents_document gps_studio_agents_tools gps_studio_agents_audit gps_studio_diagnosticlog gps_studio gps_lib_registry Qt6::Gui Qt6::Network)
