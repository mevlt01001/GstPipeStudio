gps_module(forge.codegen
           SOURCES codegen.cc literal.cc videofilter.cc audiofilter.cc transform.cc source.cc sink.cc general.cc
           DEPS cppliteral forge.parts forge.spec)
gps_test(forge.codegen codegen_test tests/codegen_test.cc)
