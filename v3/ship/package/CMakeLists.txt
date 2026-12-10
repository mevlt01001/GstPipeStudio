gps_module(ship.package SOURCES package.cpp description.cpp documents.cpp
           DEPS cppliteral engine.api model.catalog model.padkey model.plan os.files os.toolchain ship.manifest wire)
gps_test(ship.package package_test tests/package_test.cpp)
