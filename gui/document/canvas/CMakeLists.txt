# The canvas of one document: what an item may ask the canvas and the items every other builds on (base/), the links,
# template frames, the wire drawn while linking, what moves while a box is dragged and the view; the node's own code
# is the scene.
add_subdirectory(base)
add_subdirectory(link)
add_subdirectory(frame)
add_subdirectory(preview)
add_subdirectory(dragchain)
add_subdirectory(view)

gps_component(gps_gui_document_canvas QT DEPS gps_studio_documents_document gps_gui_document_canvas_base_host gps_gui_document_canvas_dragchain gps_gui_document_canvas_preview gps_gui_document_canvas_base_element gps_gui_document_canvas_link gps_gui_document_canvas_base_pad gps_gui_document_canvas_frame gps_gui_document_base_peek gps_gui_base_theme gps_pipeline_graph gps_pipeline_runtime gps_pipeline_templates Qt6::Widgets)
