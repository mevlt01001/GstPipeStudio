# GpsComponents.cmake – the component tree of docs/architecture/components.md in CMake.
#
# A leaf is one folder with include/ (its header, the only public part), src/ (its sources) and tests/; a node is a
# folder of leaves and nodes with a mainlib that only links its children. Use a leaf or a whole node, whichever is
# needed: both are targets.

# gps_component(<target> DEPS <target>... [QT])
#   The leaf in the current folder. Its sources are src/*.cpp, its headers include/*.h (listed, so AUTOMOC sees them);
#   with no sources it is header-only (INTERFACE). DEPS are linked PUBLIC: a user of the leaf gets what its header
#   needs. QT turns on AUTOMOC for a leaf with Q_OBJECT classes.
function(gps_component target)
    cmake_parse_arguments(ARG "QT" "" "DEPS" ${ARGN})
    file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
    file(GLOB headers CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp)
    if(sources)
        add_library(${target} STATIC ${sources} ${headers})
        target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_link_libraries(${target} PUBLIC ${ARG_DEPS})
        set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        if(ARG_QT)
            set_target_properties(${target} PROPERTIES AUTOMOC ON)
        endif()
    else()
        add_library(${target} INTERFACE)
        target_include_directories(${target} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
        target_link_libraries(${target} INTERFACE ${ARG_DEPS})
    endif()
endfunction()

# gps_node(<target> <child>...)
#   A node's mainlib: no code, only its children.
function(gps_node target)
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE ${ARGN})
endfunction()
