if(TARGET gps_application)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS Gui Network)
set(CMAKE_AUTOMOC ON)
if(NOT TARGET gps_core_contracts)
    add_subdirectory(${GPS_ROOT}/src/core ${CMAKE_BINARY_DIR}/src/core)
endif()
add_subdirectory(${GPS_ROOT}/external/quickjs ${CMAKE_BINARY_DIR}/external/quickjs)

add_library(gps_app_contracts INTERFACE)
target_include_directories(gps_app_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)
target_link_libraries(gps_app_contracts INTERFACE gps_core_contracts gps_pipeline Qt6::Gui)
add_library(GstPipeStudio::AppContracts ALIAS gps_app_contracts)

add_library(gps_application STATIC
    services/include/documentsession.h services/src/documentsession.cpp
    services/include/documenttiming.h services/src/documenttiming.cpp
    services/include/apppaths.h services/src/apppaths.cpp
    services/include/appservices.h services/src/appservices.cpp
    services/include/environmentservice.h services/src/environmentservice.cpp
    services/include/executionbackend.h services/src/executionbackend.cpp
    services/include/factorycatalog.h services/src/factorycatalog.cpp
    services/include/helperclient.h services/src/helperclient.cpp
    services/include/slowwatch.h services/src/slowwatch.cpp
    services/include/startupcheck.h services/src/startupcheck.cpp
    services/include/supportreport.h services/src/supportreport.cpp
    services/include/viewpreferences.h services/src/viewpreferences.cpp
    persistence/include/saveresult.h
    persistence/include/savetarget.h persistence/src/savetarget.cpp
    persistence/include/projectfile.h persistence/src/projectfile.cpp
    persistence/include/versionhistory.h persistence/src/versionhistory.cpp
    persistence/include/backupservice.h persistence/src/backupservice.cpp
    persistence/include/settings.h persistence/src/settings.cpp
    plugins/include/componentprovider.h plugins/src/componentprovider.cpp
    plugins/include/pluginpaths.h plugins/src/pluginpaths.cpp
    plugins/include/pluginlibrary.h plugins/src/pluginlibrary.cpp
    plugins/include/pluginspec.h plugins/src/pluginspec.cpp
    plugins/include/pluginscaffolder.h plugins/src/pluginscaffolder.cpp
    plugins/include/plugintoolchain.h plugins/src/plugintoolchain.cpp
    plugins/include/templatelibrary.h plugins/src/templatelibrary.cpp
    compiler/include/pipelinecompiler.h compiler/src/pipelinecompiler.cpp
    model/include/buildinfo.h
    model/include/canvasmetrics.h
    model/include/elementedit.h
    model/include/diagnosticlog.h model/src/diagnosticlog.cpp
    model/include/notice.h
    model/include/capslabel.h model/src/capslabel.cpp
    model/include/contract.h model/src/contract.cpp
    model/include/elementview.h
    controller/include/controller.h controller/src/controller.cpp
    controller/include/editsession.h controller/src/editsession.cpp
    controller/include/validationsession.h controller/src/validationsession.cpp
    controller/include/runsession.h controller/src/runsession.cpp
    controller/include/templateinstances.h controller/src/templateinstances.cpp
    controller/include/documentviews.h controller/src/documentviews.cpp
    controller/include/canvaslayout.h controller/src/canvaslayout.cpp
    controller/include/outline.h controller/src/outline.cpp
    controller/include/documentbackup.h controller/src/documentbackup.cpp
    layout/include/boxplacement.h layout/src/boxplacement.cpp
    layout/include/layoutgraph.h
    layout/include/elkengine.h layout/src/elkengine.cpp
    layout/include/layoutrunner.h layout/src/layoutrunner.cpp
    mcp/include/mcpaudit.h mcp/src/mcpaudit.cpp
    mcp/include/mcpbridge.h mcp/src/mcpbridge.cpp
    mcp/include/mcpclientinstaller.h mcp/src/mcpclientinstaller.cpp
    mcp/include/mcpservercore.h mcp/src/mcpservercore.cpp
    mcp/tools/mcp_tool_helpers.h
    mcp/tools/catalog_tools.h mcp/tools/catalog_tools.cpp
    mcp/tools/pipeline_tools.h mcp/tools/pipeline_tools.cpp
    mcp/tools/plugin_tools.h mcp/tools/plugin_tools.cpp
    mcp/tools/export_tools.h mcp/tools/export_tools.cpp
    mcp/tools/builtin_tools.h mcp/tools/builtin_tools.cpp)
target_include_directories(gps_application PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/services/include
    ${CMAKE_CURRENT_SOURCE_DIR}/persistence/include
    ${CMAKE_CURRENT_SOURCE_DIR}/plugins/include
    ${CMAKE_CURRENT_SOURCE_DIR}/compiler/include
    ${CMAKE_CURRENT_SOURCE_DIR}/model/include
    ${CMAKE_CURRENT_SOURCE_DIR}/controller/include
    ${CMAKE_CURRENT_SOURCE_DIR}/layout/include
    ${CMAKE_CURRENT_SOURCE_DIR}/mcp/include
    ${CMAKE_CURRENT_SOURCE_DIR}/mcp/tools)
target_link_libraries(gps_application PUBLIC Qt6::Gui Qt6::Network gps_app_contracts PRIVATE gps_quickjs)

target_compile_definitions(gps_application PRIVATE
    GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}"
    GPS_RUNTIME_SDK_DIR="${GPS_ROOT}/sdk/runtime"
    GPS_AGENT_PLUGIN_DIR="${GPS_ROOT}/agent_plugin/gstpipestudio")
add_library(GstPipeStudio::Application ALIAS gps_application)

set(GPS_BUILD_CHANNEL "Development" CACHE STRING "Application identity: Development or Release")
set_property(CACHE GPS_BUILD_CHANNEL PROPERTY STRINGS Development Release)
if(NOT GPS_BUILD_CHANNEL MATCHES "^(Development|Release)$")
    message(FATAL_ERROR "GPS_BUILD_CHANNEL must be Development or Release")
endif()
set(GPS_BUILD_REVISION "" CACHE STRING "Commit identity supplied by CI or container build")
set(GPS_REVISION "${GPS_BUILD_REVISION}")
if(NOT GPS_REVISION)
    execute_process(COMMAND git -c safe.directory=${GPS_ROOT} rev-parse --short HEAD
        WORKING_DIRECTORY ${GPS_ROOT} OUTPUT_VARIABLE GPS_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT GPS_REVISION)
    set(GPS_REVISION "unknown")
endif()
target_compile_definitions(gps_application PUBLIC GPS_APP_VERSION="${PROJECT_VERSION}" GPS_APP_REVISION="${GPS_REVISION}" GPS_APP_CHANNEL="${GPS_BUILD_CHANNEL}")
# elkjs 0.10.0 (EPL-2.0), unchanged: the ELK layout the layout::ElkEngine runs in QuickJS.
qt_add_resources(gps_application elk PREFIX "/layout" BASE "${GPS_ROOT}/external/elkjs" FILES "${GPS_ROOT}/external/elkjs/elk.bundled.js")
