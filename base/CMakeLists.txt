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

gps_node(gps_base gps_base_files gps_base_launchtext gps_base_runtime gps_base_capstext gps_base_pads gps_base_graph gps_base_names gps_base_templates gps_base_catalog gps_base_pipeline gps_base_nodes gps_base_actions gps_base_conf gps_base_wire)
add_library(GstPipeStudio::Base ALIAS gps_base)
