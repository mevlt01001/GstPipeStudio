add_subdirectory(service)

gps_component(gps_studio_documents_backup QT DEPS gps_studio_documents_document gps_studio_documents_backup_service Qt6::Gui Qt6::Network)
