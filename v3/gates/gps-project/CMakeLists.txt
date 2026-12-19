gps_program(gates.gps-project gps-project SOURCES main.cc
            DEPS doc.conffile doc.projectfile doc.templates gst.base json model.graph os.cli os.files os.places wire)

add_test(NAME gates.gps-project.cli_project
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_project_test.py $<TARGET_FILE:gps-project>)
set_tests_properties(gates.gps-project.cli_project PROPERTIES LABELS gates.gps-project TIMEOUT 60)
