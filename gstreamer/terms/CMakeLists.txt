# GStreamer's native objects in the product's terms: how a native pad is named in a Graph, a property spec and caps as
# the catalog's structs, and the calls that changed name in GStreamer 1.20. No Qt; knows nothing of the tree.
gps_component(gps_gstreamer_terms DEPS gps_pipeline_graph gps_pipeline_catalog PkgConfig::GST)
