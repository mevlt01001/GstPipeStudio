gps_module(ship.package SOURCES package.cc description.cc documents.cc
           DEPS cppliteral doc.privacy engine.api identifier model.catalog model.graph model.padkey model.plan os.files os.toolchain ship.manifest wire)
gps_test(ship.package package_test tests/package_test.cc DEPS model.caps)
