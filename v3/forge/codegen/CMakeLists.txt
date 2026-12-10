gps_module(forge.codegen
           SOURCES codegen.cpp literal.cpp videofilter.cpp audiofilter.cpp transform.cpp source.cpp sink.cpp general.cpp
           DEPS cppliteral forge.spec)
gps_test(forge.codegen codegen_test tests/codegen_test.cpp)
