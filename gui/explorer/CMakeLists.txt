# The Explorer view: its rows (base/entry), sections (base/source), what is done with a row and how it looks; the node's
# own code is the view; renaming in place is its part.
add_subdirectory(base)

gps_component(gps_gui_explorer QT DEPS gps_studio_base_savetarget gps_studio_base_projecttarget gps_gui_explorer_base_entry gps_gui_explorer_base_look gps_gui_explorer_base_operations gps_gui_explorer_base_source gps_gui_base_icons gps_gui_base_theme Qt6::Widgets PARTS rename)
