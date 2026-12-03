# Laying out a canvas: what a layout engine is asked and answers, ELK in QuickJS, running it off the window's thread,
# and placing a new box where it collides with nothing.
add_subdirectory(graph)
add_subdirectory(elk)
add_subdirectory(runner)
gps_node(gps_vocabulary_canvas_layout gps_vocabulary_canvas_layout_graph gps_vocabulary_canvas_layout_elk gps_vocabulary_canvas_layout_runner)
