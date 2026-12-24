gps_module(os.cli SOURCES cli.cc)
target_compile_definitions(gps_os_cli PRIVATE GPS_VERSION="${PROJECT_VERSION}")
gps_test(os.cli cli_test tests/cli_test.cc)
