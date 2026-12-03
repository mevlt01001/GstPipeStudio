gps_component(gps_vocabulary_buildinfo QT DEPS Qt6::Gui)
target_compile_definitions(gps_vocabulary_buildinfo INTERFACE GPS_APP_VERSION="${PROJECT_VERSION}"
    GPS_APP_REVISION="${GPS_REVISION}" GPS_APP_CHANNEL="${GPS_BUILD_CHANNEL}")
