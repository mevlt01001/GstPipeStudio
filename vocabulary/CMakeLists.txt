# The words the studio and the window share, in Qt Core/Gui (gps_language): a message for the user, what this build is,
# the pipeline's types in Qt text, a support request, what the app remembers and the per-user folders, what the canvas
# shows (canvas/), files and saving (files/), and what can be placed on a canvas (components/). Words that only one
# module uses live in that module.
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
