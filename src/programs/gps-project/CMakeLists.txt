gps_program(programs.gps-project gps-project SOURCES main.cc
            DEPS doc.conffile doc.projectfile doc.templates gst.base json model.graph os.cli os.files os.places wire)

gps_script_test(programs.gps-project cli_project_test ARGS $<TARGET_FILE:gps-project>)
