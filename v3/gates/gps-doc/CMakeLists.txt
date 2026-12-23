gps_program(gates.gps-doc gps-doc SOURCES main.cc
            DEPS doc.backups doc.conffile doc.diagram doc.timeline doc.editops doc.editrules doc.library doc.view doc.session doc.templates doc.versions model.capswords model.graph model.padkey engine.api engine.supervisor forge.store gst.base json layoutengine os.cli os.files os.places wire)
add_dependencies(gps-doc gps-engine-worker)

add_test(NAME gates.gps-doc.cli_doc
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_doc_test.py $<TARGET_FILE:gps-doc>)
set_tests_properties(gates.gps-doc.cli_doc PROPERTIES LABELS gates.gps-doc TIMEOUT 120)
