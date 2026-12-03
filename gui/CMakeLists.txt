if(NOT TARGET gps_application)
    add_subdirectory(${GPS_ROOT}/studio ${CMAKE_BINARY_DIR}/studio)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

# The window, Qt Widgets, no GStreamer: every part uses what is inside it and its ancestors' base/
# (scripts/check_architecture.py).
add_subdirectory(base)
add_subdirectory(chrome)
add_subdirectory(tabclose)
add_subdirectory(dialogs)
add_subdirectory(notifications)
add_subdirectory(explorer)
add_subdirectory(document)

# The window's own code: MainWindow, the tabs and the open files, the commands and menus, and the flows that put the
# parts together (saving, a file changed on disk, files and components, templates, custom plugins).
gps_component(gps_gui QT DEPS gps_application gps_gui_base gps_gui_chrome gps_gui_tabclose gps_gui_dialogs gps_gui_notifications gps_gui_explorer gps_gui_document
    gps_studio_documents_document gps_gui_document_canvas gps_studio_documents_backup gps_gui_base_diskchange gps_studio_backups gps_lib_savetarget gps_studio_projecttarget gps_studio gps_studio_documents gps_lib_settings gps_lib_componentprovider gps_studio_diagnosticlog gps_lib_notice gps_lib_launchtext gps_studio_export gps_lib_versionhistory gps_lib_buildinfo gps_gui_document_canvas_view gps_gui_chrome_activityrail gps_gui_chrome_commandbar gps_gui_dialogs_filedialog gps_gui_base_prompt gps_gui_dialogs_about gps_gui_chrome_palette gps_gui_dialogs_export gps_gui_dialogs_onboarding gps_gui_document_drawer gps_gui_explorer_base_source gps_gui_document_drawer_base_frame gps_gui_base_docks gps_gui_document_drawer_properties gps_gui_document_setup gps_gui_document_panes_log gps_gui_document_panes_metrics gps_gui_document_panes_validation gps_gui_document_panes_statusbar gps_gui_base_icons gps_gui_base_theme gps_lib_templates gps_gui_dialogs_newproject gps_lib_projectfile gps_lib_supportreport gps_gui_explorer_base_entry gps_gui_explorer_base_look gps_gui_explorer_base_operations gps_lib_conf gps_studio_plugins gps_studio_plugins_scaffold gps_gui_dialogs_plugineditor gps_gui_dialogs_pluginwizard gps_studio_templates gps_lib_contract Qt6::Widgets)
add_library(GstPipeStudio::GUI ALIAS gps_gui)
