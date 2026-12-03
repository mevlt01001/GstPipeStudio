gps_component(gps_studio_export_build DEPS Qt6::Core)
target_compile_definitions(gps_studio_export_build PRIVATE GPS_RUNTIME_SDK_DIR="${GPS_ROOT}/sdk/runtime")
