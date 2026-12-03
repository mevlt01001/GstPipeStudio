# One open document, a tab of the window: a quick look into a template (base/peek, the canvas and the drawer both show
# it), its canvas, its drawer, its panes and the setup page; the node's own code is the Document.
add_subdirectory(base)
add_subdirectory(canvas)
add_subdirectory(drawer)
add_subdirectory(panes)
add_subdirectory(setup)

gps_component(gps_gui_document QT DEPS gps_pipeline_launchtext gps_studio_documents_document gps_studio_documents_backup gps_vocabulary_files_savetarget gps_studio_documents gps_gui_document_canvas gps_gui_document_canvas_view gps_gui_document_canvas_link gps_gui_base_diskchange gps_gui_document_drawer gps_gui_document_drawer_base_frame gps_gui_document_setup gps_gui_document_panes_log gps_gui_document_panes_metrics gps_gui_document_panes_validation gps_gui_document_panes_statusbar gps_pipeline_conf Qt6::Widgets)
