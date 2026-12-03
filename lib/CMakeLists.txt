# The root's base: the product's language, pure C++17, that every part of the tree may use (the authored pipeline,
# its files and what GStreamer reports about it). Its leaves build on each other in dependency order; wire owns json.
add_subdirectory(files)
add_subdirectory(launchtext)
add_subdirectory(runtime)
add_subdirectory(capstext)
add_subdirectory(pads)
add_subdirectory(graph)
add_subdirectory(names)
add_subdirectory(templates)
add_subdirectory(catalog)
add_subdirectory(pipeline)
add_subdirectory(nodes)
add_subdirectory(actions)
add_subdirectory(conf)
add_subdirectory(wire)

# The libraries written with Qt (Core only), built when Qt is there: the language in Qt text, the per-user folders, one
# call of an engine program, a project's file and a file's earlier versions, a custom element's specification, where a
# document is saved, what can be placed on a canvas, and what export writes into generated C++.
find_package(Qt6 QUIET COMPONENTS Core)
if(TARGET Qt6::Core)
    set(CMAKE_AUTOMOC ON)
    add_subdirectory(contract)
    add_subdirectory(apppaths)
    add_subdirectory(pluginpaths)
    add_subdirectory(helperclient)
    add_subdirectory(pluginspec)
    add_subdirectory(projectfile)
    add_subdirectory(versionhistory)
    add_subdirectory(saveresult)
    add_subdirectory(savetarget)
    add_subdirectory(componentprovider)
    add_subdirectory(boundaryports)
    add_subdirectory(cescape)
endif()

gps_node(gps_lib gps_lib_files gps_lib_launchtext gps_lib_runtime gps_lib_capstext gps_lib_pads gps_lib_graph gps_lib_names gps_lib_templates gps_lib_catalog gps_lib_pipeline gps_lib_nodes gps_lib_actions gps_lib_conf gps_lib_wire)
add_library(GstPipeStudio::Lib ALIAS gps_lib)
