gps_module(forge.workshop SOURCES workshop.cc
           DEPS engine.api forge.blocks forge.codegen forge.parts forge.script forge.spec forge.store forge.way model.catalog os.files os.toolchain wire)
gps_test(forge.workshop workshop_test tests/workshop_test.cc DEPS model.caps)
