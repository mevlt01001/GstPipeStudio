# One document: its plan, what it is saved to and the sessions that work on it. base/ is what the controller and its
# parts share; views, validation and run are its sessions (its header shows them), import is its own private part.
add_subdirectory(base)
add_subdirectory(views)
add_subdirectory(validation)
add_subdirectory(run)

gps_component(gps_studio_documents_document QT DEPS gps_studio_documents_document_views gps_studio_documents_document_validation gps_studio_documents_document_run gps_studio_documents_document_base_canvaslayout gps_studio_documents_document_base_edit gps_studio_documents_document_base_templatecopies gps_lib_layout_placement gps_lib_notice gps_studio_diagnosticlog gps_lib_contract gps_lib_canvasmetrics gps_lib_elementview gps_lib_elementedit gps_lib_buildinfo gps_lib_savetarget gps_lib_pluginpaths gps_studio gps_studio_documents_document_base_slowwatch gps_lib_supportreport gps_lib_pipeline gps_lib_actions gps_lib_conf gps_lib_templates Qt6::Gui Qt6::Network PARTS import)
