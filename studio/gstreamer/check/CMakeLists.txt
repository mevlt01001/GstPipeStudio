add_subdirectory(startup)

gps_component(gps_studio_gstreamer_check QT DEPS gps_studio_catalog gps_studio_gstreamer_check_startup Qt6::Gui Qt6::Network)
