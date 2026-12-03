# What the canvas shows: the size of an element box, what is drawn of an element, what a properties page hands back,
# and laying the boxes out.
add_subdirectory(canvasmetrics)
add_subdirectory(elementview)
add_subdirectory(elementedit)
add_subdirectory(layout)

gps_node(gps_vocabulary_canvas gps_vocabulary_canvas_canvasmetrics gps_vocabulary_canvas_elementview
         gps_vocabulary_canvas_elementedit gps_vocabulary_canvas_layout)
