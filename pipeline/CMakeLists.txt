# The authored pipeline, pure C++17 (docs/architecture/components.md, 2): one folder per component, a mainlib per node.
add_subdirectory(text)
add_subdirectory(runtime)
add_subdirectory(capstext)
add_subdirectory(graph)
add_subdirectory(templates)
add_subdirectory(catalog)
add_subdirectory(document)
add_subdirectory(formats)

gps_node(gps_pipeline gps_pipeline_text gps_pipeline_runtime gps_pipeline_capstext gps_pipeline_graph gps_pipeline_templates
         gps_pipeline_catalog gps_pipeline_document gps_pipeline_formats)
add_library(GstPipeStudio::Pipeline ALIAS gps_pipeline)
