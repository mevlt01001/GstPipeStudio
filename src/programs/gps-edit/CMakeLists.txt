gps_program(programs.gps-edit gps-edit SOURCES main.cc
            DEPS doc.backups doc.conffile doc.diagram doc.timeline doc.editops doc.editrules doc.launchsyntax doc.examples doc.library doc.mending doc.picture doc.privacy doc.problems doc.view doc.session doc.sharelink doc.templates doc.versions model.capswords model.graph model.padkey model.plan engine.api engine.supervisor forge.store gst.base json layoutengine routing os.cli os.files os.places wire)
add_dependencies(gps-edit gps-engine-worker)

gps_script_test(programs.gps-edit cli_edit_test ARGS $<TARGET_FILE:gps-edit>)
