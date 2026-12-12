gps_module(forge.workshop SOURCES workshop.cpp
           DEPS engine.api forge.codegen forge.spec forge.store model.catalog os.files os.toolchain wire)
gps_test(forge.workshop workshop_test tests/workshop_test.cpp)
