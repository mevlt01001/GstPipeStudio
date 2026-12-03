# The authored pipeline, pure C++17 (docs/architecture/module-guide.md, 3): the model every level above uses, so its
# leaves are the level's foundation, in dependency order; wire owns json.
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

gps_node(gps_pipeline gps_pipeline_files gps_pipeline_launchtext gps_pipeline_runtime gps_pipeline_capstext gps_pipeline_pads gps_pipeline_graph gps_pipeline_names gps_pipeline_templates gps_pipeline_catalog gps_pipeline_pipeline gps_pipeline_nodes gps_pipeline_actions gps_pipeline_conf gps_pipeline_wire)
add_library(GstPipeStudio::Pipeline ALIAS gps_pipeline)
