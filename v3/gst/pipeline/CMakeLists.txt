gps_module(gst.pipeline SOURCES pipeline.cpp meter.cpp bin_host.cpp DEPS gst.base gst.value model.caps model.meter model.padkey model.plan)
gps_test(gst.pipeline pipeline_test tests/pipeline_test.cpp)
gps_test(gst.pipeline meter_test tests/meter_test.cpp)
