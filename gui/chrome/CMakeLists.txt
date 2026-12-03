# Around the canvas: the command bar with the menus, the activity rail at the left edge, the Ctrl+K palette.
add_subdirectory(commandbar)
add_subdirectory(activityrail)
add_subdirectory(palette)

gps_node(gps_gui_chrome gps_gui_chrome_commandbar gps_gui_chrome_activityrail gps_gui_chrome_palette)
