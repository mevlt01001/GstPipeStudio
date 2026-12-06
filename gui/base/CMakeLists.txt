# What every part of the window builds on: the colour scheme and icons, asking the user, why a file changed on disk,
# and the dock widgets.
add_subdirectory(theme)
add_subdirectory(brand)
add_subdirectory(icons)
add_subdirectory(prompt)
add_subdirectory(diskchange)
add_subdirectory(docks)

gps_node(gps_gui_base gps_gui_base_theme gps_gui_base_brand gps_gui_base_icons gps_gui_base_prompt gps_gui_base_diskchange gps_gui_base_docks)
