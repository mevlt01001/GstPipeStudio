gps_component(gps_app_compiler_modulebuild DEPS Qt6::Core)
target_compile_definitions(gps_app_compiler_modulebuild PRIVATE GPS_RUNTIME_SDK_DIR="${GPS_ROOT}/sdk/runtime")
