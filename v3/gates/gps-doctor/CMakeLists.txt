gps_program(gates.gps-doctor gps-doctor SOURCES main.cc
            DEPS doc.environment doc.support engine.supervisor forge.store gst.base json model.catalog os.cli os.files os.machine os.places wire)
target_compile_definitions(gps-doctor PRIVATE GPS_VERSION="${PROJECT_VERSION}")
add_dependencies(gps-doctor gps-engine-worker)

add_test(NAME gates.gps-doctor.cli_doctor
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_doctor_test.py $<TARGET_FILE:gps-doctor>)
set_tests_properties(gates.gps-doctor.cli_doctor PROPERTIES LABELS gates.gps-doctor TIMEOUT 120)
