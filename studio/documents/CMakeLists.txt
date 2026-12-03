# The open documents: each one's controller (document/) and hot-exit backup (backup/), opened and closed together.
add_subdirectory(document)
add_subdirectory(backup)

gps_component(gps_studio_documents QT DEPS gps_studio_documents_document gps_studio_documents_backup Qt6::Gui Qt6::Network)
