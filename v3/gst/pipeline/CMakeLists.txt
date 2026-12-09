gps_module(gst.pipeline SOURCES pipeline.cpp bin_host.cpp DEPS gst.base gst.value model.caps model.padkey model.plan)
gps_test(gst.pipeline pipeline_test tests/pipeline_test.cpp)
