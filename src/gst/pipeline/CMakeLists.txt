gps_module(gst.pipeline SOURCES pipeline.cc ending.cc frames.cc meter.cc bin_host.cc DEPS gst.base gst.mismatch gst.registry gst.value model.caps model.meter model.mismatch model.padkey model.plan os.packages LIBS PkgConfig::GST)
gps_test(gst.pipeline pipeline_test tests/pipeline_test.cc)
gps_test(gst.pipeline frames_test tests/frames_test.cc)
gps_test(gst.pipeline meter_test tests/meter_test.cc)
