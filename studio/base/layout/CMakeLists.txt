# Laying out a canvas: what a layout engine is asked and answers, ELK in QuickJS, running it off the window's thread,
# and placing a new box where it collides with nothing.
add_subdirectory(graph)
add_subdirectory(elk)
add_subdirectory(runner)
add_subdirectory(placement)

gps_node(gps_studio_base_layout gps_studio_base_layout_graph gps_studio_base_layout_elk gps_studio_base_layout_runner gps_studio_base_layout_placement)
