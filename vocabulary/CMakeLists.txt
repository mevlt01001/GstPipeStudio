# Shared Qt Core/Gui types and helpers (notice, buildinfo, contract, supportreport, apppaths, settings, canvas/,
# files/, components/).
find_package(Qt6 REQUIRED COMPONENTS Core Gui)
set(CMAKE_AUTOMOC ON)

add_subdirectory(notice)
add_subdirectory(buildinfo)
add_subdirectory(contract)
add_subdirectory(supportreport)
add_subdirectory(apppaths)
add_subdirectory(settings)
add_subdirectory(canvas)
add_subdirectory(files)
add_subdirectory(components)

gps_node(gps_vocabulary gps_vocabulary_notice gps_vocabulary_buildinfo gps_vocabulary_contract gps_vocabulary_supportreport
         gps_vocabulary_apppaths gps_vocabulary_settings gps_vocabulary_canvas gps_vocabulary_files gps_vocabulary_components)
