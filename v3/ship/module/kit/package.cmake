# package.cmake – how a packaged pipeline is built: gps_packaged_pipeline(<name> <source>) makes lib<name>.so.
# <source> is one GPS_PACKAGED_PIPELINE of module.h. This file and all it needs are in one folder, the kit.
find_package(PkgConfig REQUIRED)
pkg_check_modules(GPS_PACKAGE_GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-base-1.0)
find_package(Threads REQUIRED)
set(GPS_PACKAGE_KIT ${CMAKE_CURRENT_LIST_DIR})

function(gps_packaged_pipeline name source)
    add_library(${name} MODULE ${source})
    target_compile_features(${name} PRIVATE cxx_std_17)
    target_include_directories(${name} PRIVATE ${GPS_PACKAGE_KIT})
    target_link_libraries(${name} PRIVATE ${GPS_PACKAGE_KIT}/libgpspackage.a PkgConfig::GPS_PACKAGE_GST Threads::Threads ${CMAKE_DL_LIBS})
    # nodelete: GStreamer keeps pointers into a plugin. exports.map: what the library shows. -s: no symbols for a debugger.
    target_link_options(${name} PRIVATE -Wl,-z,nodelete -Wl,--no-undefined -Wl,--version-script=${GPS_PACKAGE_KIT}/exports.map -s)
endfunction()
