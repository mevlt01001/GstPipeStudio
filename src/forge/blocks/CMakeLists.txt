gps_module(forge.blocks SOURCES blocks.cc edit.cc DEPS forge.script forge.spec json)
gps_test(forge.blocks blocks_test tests/blocks_test.cc)
gps_test(forge.blocks edit_test tests/edit_test.cc)
