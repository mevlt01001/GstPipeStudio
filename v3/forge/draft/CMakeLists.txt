gps_module(forge.draft SOURCES draft.cc DEPS forge.parts forge.script forge.workshop wire)
gps_test(forge.draft draft_test tests/draft_test.cc DEPS engine.api forge.spec os.files)
