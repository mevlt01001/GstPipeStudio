# The right drawer and the Properties and Caps tabs: the drawer frame and the property input every page builds on
# (base/), the pages, and the slot a panel page shows them in; the node's own code is the editing flows.
add_subdirectory(base)
add_subdirectory(picker)
add_subdirectory(properties)
add_subdirectory(caps)
add_subdirectory(newtemplate)
add_subdirectory(templateparams)
add_subdirectory(slot)

gps_component(gps_gui_document_drawer QT DEPS gps_studio_documents_document gps_gui_document_drawer_base_frame gps_gui_document_drawer_slot gps_gui_document_drawer_caps gps_gui_document_drawer_picker gps_gui_document_drawer_properties gps_gui_document_drawer_newtemplate gps_gui_document_drawer_templateparams gps_pipeline_capstext gps_pipeline_templates Qt6::Widgets)
