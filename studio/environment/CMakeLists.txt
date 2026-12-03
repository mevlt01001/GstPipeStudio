add_subdirectory(startup)

gps_component(gps_studio_environment QT DEPS gps_studio_environment_startup gps_studio_supportreport gps_studio_buildinfo Qt6::Gui Qt6::Network)
