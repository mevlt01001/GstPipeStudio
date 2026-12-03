# What every part of the window builds on: the colour scheme and icons, asking the user, why a file changed on disk,
# the dock widgets, and the MCP client bar and inspector (shown by the window and by the onboarding tour).
add_subdirectory(theme)
add_subdirectory(icons)
add_subdirectory(prompt)
add_subdirectory(diskchange)
add_subdirectory(docks)
add_subdirectory(mcpclientbar)
add_subdirectory(mcpinspector)

gps_node(gps_gui_base gps_gui_base_theme gps_gui_base_icons gps_gui_base_prompt gps_gui_base_diskchange gps_gui_base_docks gps_gui_base_mcpclientbar gps_gui_base_mcpinspector)
