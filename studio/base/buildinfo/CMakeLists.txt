gps_component(gps_studio_base_buildinfo QT DEPS Qt6::Gui Qt6::Network)
target_compile_definitions(gps_studio_base_buildinfo INTERFACE GPS_APP_VERSION="${PROJECT_VERSION}"
    GPS_APP_REVISION="${GPS_REVISION}" GPS_APP_CHANNEL="${GPS_BUILD_CHANNEL}")
