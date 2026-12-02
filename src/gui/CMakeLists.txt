if(NOT TARGET gps_application)
    add_subdirectory(${GPS_ROOT}/src/app ${CMAKE_BINARY_DIR}/src/app)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

add_library(gps_gui_contracts INTERFACE)
target_include_directories(gps_gui_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
add_library(GstPipeStudio::GuiContracts ALIAS gps_gui_contracts)

add_library(gps_gui STATIC
    shell/include/flows.h shell/src/flows.cpp
    shell/include/panelslot.h shell/src/panelslot.cpp
    canvas/include/canvasscene.h canvas/src/canvasscene.cpp
    canvas/include/canvasview.h canvas/src/canvasview.cpp
    canvas/include/elementitem.h canvas/src/elementitem.cpp
    canvas/include/headerbutton.h canvas/src/headerbutton.cpp
    canvas/include/linkitem.h canvas/src/linkitem.cpp
    canvas/include/paditem.h canvas/src/paditem.cpp
    canvas/include/templateframeitem.h canvas/src/templateframeitem.cpp
    canvas/src/connectionpreview.cpp
    shell/include/drawer.h shell/src/drawer.cpp
    shell/include/mainwindow.h shell/src/mainwindow.cpp
    shell/include/panels.h shell/src/panels.cpp
    shell/include/document.h shell/src/document.cpp
    shell/include/documenttabs.h shell/src/documenttabs.cpp
    shell/include/commandset.h shell/src/commandset.cpp
    shell/include/contextmenus.h shell/src/contextmenus.cpp
    shell/include/prompt.h shell/src/prompt.cpp
    shell/include/saveflow.h shell/src/saveflow.cpp
    shell/include/diskchange.h
    shell/include/documentregistry.h shell/src/documentregistry.cpp
    shell/include/pluginstudio.h shell/src/pluginstudio.cpp
    widgets/include/pluginwizarddialog.h widgets/src/pluginwizarddialog.cpp
    widgets/include/plugineditorwindow.h widgets/src/plugineditorwindow.cpp
    widgets/include/newprojectdialog.h widgets/src/newprojectdialog.cpp
    widgets/include/notificationoverlay.h widgets/src/notificationoverlay.cpp
    widgets/include/onboardingdialog.h widgets/src/onboardingdialog.cpp
    shell/include/fileoperations.h shell/src/fileoperations.cpp
    explorer/include/exploreroperations.h
    explorer/include/explorerentry.h explorer/src/explorerentry.cpp
    explorer/include/explorersource.h explorer/src/explorersource.cpp
    explorer/include/explorerlook.h explorer/src/explorerlook.cpp
    explorer/include/explorer.h explorer/src/explorer.cpp
    widgets/include/tabclosebutton.h widgets/src/tabclosebutton.cpp
    style/include/theme.h style/src/theme.cpp
    style/include/icons.h style/src/icons.cpp
    pages/include/capspage.h pages/src/capspage.cpp
    pages/include/pickerpage.h pages/src/pickerpage.cpp
    pages/include/propertypage.h pages/src/propertypage.cpp
    pages/include/setuppage.h pages/src/setuppage.cpp
    pages/include/templatepage.h pages/src/templatepage.cpp
    pages/include/templateparamspage.h pages/src/templateparamspage.cpp
    widgets/include/capsfieldeditor.h widgets/src/capsfieldeditor.cpp
    widgets/include/factorydelegate.h widgets/src/factorydelegate.cpp
    widgets/include/logpanel.h widgets/src/logpanel.cpp
    widgets/include/mcpclientbar.h widgets/src/mcpclientbar.cpp
    widgets/include/mcpinspectorpanel.h widgets/src/mcpinspectorpanel.cpp
    style/include/wheelguard.h style/src/wheelguard.cpp
    widgets/include/propertyeditor.h widgets/src/propertyeditor.cpp
    widgets/include/spinner.h widgets/src/spinner.cpp
    widgets/include/updatepanel.h widgets/src/updatepanel.cpp
    widgets/include/telemetrypanel.h widgets/src/telemetrypanel.cpp
    widgets/include/templatepeek.h widgets/src/templatepeek.cpp
    widgets/include/validationindicator.h widgets/src/validationindicator.cpp
    widgets/include/commandpalette.h widgets/src/commandpalette.cpp
    widgets/include/activityrail.h widgets/src/activityrail.cpp
    widgets/include/exportdialog.h widgets/src/exportdialog.cpp
    widgets/include/windowchrome.h widgets/src/windowchrome.cpp widgets/src/aboutdialog.cpp)
target_include_directories(gps_gui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/style/include
    ${CMAKE_CURRENT_SOURCE_DIR}/canvas/include
    ${CMAKE_CURRENT_SOURCE_DIR}/shell/include
    ${CMAKE_CURRENT_SOURCE_DIR}/explorer/include
    ${CMAKE_CURRENT_SOURCE_DIR}/pages/include
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets/include)
target_link_libraries(gps_gui PUBLIC Qt6::Widgets gps_application gps_gui_contracts)
add_library(GstPipeStudio::GUI ALIAS gps_gui)

qt_add_resources(gps_gui branding PREFIX "/brand" BASE "${GPS_ROOT}/apps/studio/assets/logo"
    FILES "${GPS_ROOT}/apps/studio/assets/logo/gstpipestudio.svg" "${GPS_ROOT}/apps/studio/assets/logo/animation.gif")
qt_add_resources(gps_gui appicon PREFIX "/brand" BASE "${GPS_ROOT}/apps/studio/packaging/icons/hicolor/64x64/apps"
    FILES "${GPS_ROOT}/apps/studio/packaging/icons/hicolor/64x64/apps/gstpipestudio.png")
