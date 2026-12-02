if(NOT TARGET gps_application)
    add_subdirectory(${GPS_ROOT}/src/app ${CMAKE_BINARY_DIR}/src/app)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

add_library(gps_gui_contracts INTERFACE)
target_include_directories(gps_gui_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
add_library(GstPipeStudio::GuiContracts ALIAS gps_gui_contracts)

# Presentation, Qt Widgets (docs/architecture/components.md, 6): one folder per component, a mainlib per node, each
# node using only the ones before it.
foreach(node style controls canvas frames pages panes dialogs explorer chrome document window)
    add_subdirectory(${node})
endforeach()
gps_node(gps_gui gps_application Qt6::Widgets gps_gui_contracts gps_gui_style gps_gui_controls gps_gui_canvas gps_gui_frames gps_gui_pages gps_gui_panes
         gps_gui_dialogs gps_gui_explorer gps_gui_chrome gps_gui_document gps_gui_window)
add_library(GstPipeStudio::GUI ALIAS gps_gui)
