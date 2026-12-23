gps_module(doc.hotexit SOURCES hotexit.cc DEPS doc.backups doc.session
               doc.conffile os.clock)
gps_test(doc.hotexit hotexit_test tests/hotexit_test.cc DEPS doc.backups
         doc.session engine.api model.graph os.clock os.files)
