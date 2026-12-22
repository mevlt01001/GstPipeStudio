gps_module(forge.trial SOURCES trial.cc DEPS engine.api engine.policy forge.spec forge.store model.plan os.files wire)
gps_test(forge.trial trial_test tests/trial_test.cc)
