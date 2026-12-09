# module.cmake – declares one v3 module: one folder, one target, its uses (DEPS) and its tests.
#
#   gps_module(<name> [SOURCES ...] [DEPS <module> ...] [LIBS <external> ...])
#   gps_test(<module> <test-name> <source> [ENV ...])
#
# <name> is the module's dotted name (model.padkey); its target is gps_<name with _> (gps_model_padkey).
# Every module includes headers as "<folder>/<file>.h" from the v3 root; scripts/check_uses.py makes sure
# a module includes only its own headers and those of the modules in its DEPS.

function(gps_target out name)
    string(REPLACE "." "_" t "${name}")
    set(${out} "gps_${t}" PARENT_SCOPE)
endfunction()

function(gps_module name)
    cmake_parse_arguments(M "" "" "SOURCES;DEPS;LIBS" ${ARGN})
    gps_target(target ${name})
    set(deps "")
    foreach(d IN LISTS M_DEPS)
        gps_target(dt ${d})
        list(APPEND deps ${dt})
    endforeach()
    if(M_SOURCES)
        add_library(${target} STATIC ${M_SOURCES})
        target_include_directories(${target} PUBLIC ${GPS_V3_ROOT})
        target_link_libraries(${target} PUBLIC ${deps} ${M_LIBS})
    else()
        add_library(${target} INTERFACE)
        target_include_directories(${target} INTERFACE ${GPS_V3_ROOT})
        target_link_libraries(${target} INTERFACE ${deps} ${M_LIBS})
    endif()
endfunction()

function(gps_test module name source)
    cmake_parse_arguments(T "" "" "ENV" ${ARGN})
    gps_target(target ${module})
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ${target} gps_testing)
    add_test(NAME ${module}.${name} COMMAND ${name})
    set_tests_properties(${module}.${name} PROPERTIES LABELS ${module} TIMEOUT 60)
    if(T_ENV)
        set_tests_properties(${module}.${name} PROPERTIES ENVIRONMENT "${T_ENV}")
    endif()
endfunction()

# gps_program(<dotted name> <executable> SOURCES ... DEPS ...): a gate, a program that wires modules and holds no rule.
function(gps_program name exe)
    cmake_parse_arguments(P "" "" "SOURCES;DEPS" ${ARGN})
    set(deps "")
    foreach(d IN LISTS P_DEPS)
        gps_target(dt ${d})
        list(APPEND deps ${dt})
    endforeach()
    add_executable(${exe} ${P_SOURCES})
    target_link_libraries(${exe} PRIVATE ${deps})
endfunction()

# gps_plugin(<dotted name> <library> SOURCES ... DEPS ...): a gate that is a GStreamer plugin, lib<library>.so in
# ${CMAKE_BINARY_DIR}/plugins (a folder of its own, for GST_PLUGIN_PATH).
function(gps_plugin name lib)
    cmake_parse_arguments(P "" "" "SOURCES;DEPS" ${ARGN})
    set(deps "")
    foreach(d IN LISTS P_DEPS)
        gps_target(dt ${d})
        list(APPEND deps ${dt})
    endforeach()
    add_library(${lib} MODULE ${P_SOURCES})
    target_link_libraries(${lib} PRIVATE ${deps})
    set_target_properties(${lib} PROPERTIES PREFIX "lib" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins)
endfunction()
