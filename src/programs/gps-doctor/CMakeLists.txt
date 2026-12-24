gps_program(programs.gps-doctor gps-doctor SOURCES main.cc
            DEPS doc.environment doc.support engine.supervisor forge.store gst.base json model.catalog os.cli os.files os.machine os.places os.toolchain wire)
target_compile_definitions(gps-doctor PRIVATE GPS_VERSION="${PROJECT_VERSION}")
add_dependencies(gps-doctor gps-engine-worker)

gps_script_test(programs.gps-doctor cli_doctor_test ARGS $<TARGET_FILE:gps-doctor>)
