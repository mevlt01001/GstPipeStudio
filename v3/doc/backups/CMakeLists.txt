gps_module(doc.backups SOURCES backups.cc DEPS os.files)
gps_test(doc.backups backups_test tests/backups_test.cc DEPS os.files)
