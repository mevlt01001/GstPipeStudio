# GpsComponents.cmake – the component tree of docs/architecture/components.md in CMake.
#
# A leaf is one folder with its header and source side by side, and its tests/. A node is a folder that has code of its
# own and parts or members in subfolders; it takes one of three shapes (.agents/skills/component-tree):
#   owner   gps_component(... PARTS ...)  its class puts its parts together; the parts are private to it
#   family  gps_family(...)               its class is the base; its members derive from it
#   level   gps_node(...)                 core, pipeline, engine, app, gui: only links its children
# Use a leaf or a whole node, whichever is needed: both are targets.

# Target name of a subfolder: the parent's target and the folder name (gps_gui_document + tabs = gps_gui_document_tabs).
function(_gps_child_targets out parent)
    set(targets)
    foreach(child ${ARGN})
        list(APPEND targets ${parent}_${child})
    endforeach()
    set(${out} ${targets} PARENT_SCOPE)
endfunction()

function(_gps_library target)
    cmake_parse_arguments(ARG "QT" "" "DEPS;PRIVATE_DEPS" ${ARGN})
    file(GLOB sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.c)
    file(GLOB headers CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.h ${CMAKE_CURRENT_SOURCE_DIR}/*.hpp)
    if(sources)
        add_library(${target} STATIC ${sources} ${headers})
        target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(${target} PUBLIC ${ARG_DEPS} PRIVATE ${ARG_PRIVATE_DEPS})
        set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        if(ARG_QT)
            set_target_properties(${target} PROPERTIES AUTOMOC ON)
        endif()
    else()
        if(ARG_PRIVATE_DEPS)
            message(FATAL_ERROR "${target}: a header-only component cannot have private parts")
        endif()
        add_library(${target} INTERFACE)
        target_include_directories(${target} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(${target} INTERFACE ${ARG_DEPS})
    endif()
endfunction()

# gps_component(<target> [QT] DEPS <target>... [PARTS <folder>...])
#   The component in the current folder. Its sources are its *.cpp, its headers its *.h (listed, so AUTOMOC sees them);
#   with no sources it is header-only (INTERFACE). DEPS are linked PUBLIC: a user of the component gets what its header
#   needs. QT turns on AUTOMOC for Q_OBJECT classes.
#   PARTS makes it an owner node: each part is a subfolder (target <target>_<folder>), linked PRIVATE, so only this
#   component can include a part's header; nobody else sees it.
function(gps_component target)
    cmake_parse_arguments(ARG "QT" "" "DEPS;PARTS" ${ARGN})
    foreach(part ${ARG_PARTS})
        add_subdirectory(${part})
    endforeach()
    _gps_child_targets(parts ${target} ${ARG_PARTS})
    set(qt)
    if(ARG_QT)
        set(qt QT)
    endif()
    _gps_library(${target} ${qt} DEPS ${ARG_DEPS} PRIVATE_DEPS ${parts})
endfunction()

# gps_language(<target> [QT] DEPS <target>... [PARTS <folder>...])
#   Words, not a part: types, pure functions, protocols and tools that know no part and keep no application state (the
#   pipeline graph, a notice, the helper-program call). Built like gps_component; scripts/check_architecture.py sees it
#   inside its owner only and keeps it at the lowest owner of its users. QT: written with Qt Core/Gui;
#   PkgConfig::GST in DEPS: with GStreamer; otherwise pure C++17.
function(gps_language target)
    gps_component(${target} ${ARGN})
endfunction()

# gps_family(<target> [QT] DEPS <target>... MEMBERS <folder>...)
#   A family node: the code in the current folder is the base the members share (target <target>_base); each member is
#   a subfolder (target <target>_<folder>) that links <target>_base and nothing of its siblings. <target> links the base
#   and every member; the base never uses a member.
function(gps_family target)
    cmake_parse_arguments(ARG "QT" "" "DEPS;MEMBERS" ${ARGN})
    set(qt)
    if(ARG_QT)
        set(qt QT)
    endif()
    _gps_library(${target}_base ${qt} DEPS ${ARG_DEPS})
    foreach(member ${ARG_MEMBERS})
        add_subdirectory(${member})
    endforeach()
    _gps_child_targets(members ${target} ${ARG_MEMBERS})
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE ${target}_base ${members})
endfunction()

# gps_node(<target> <child>...)
#   A level's mainlib (core, pipeline, engine, app, gui) or a folder still waiting to become an owner or a family: no
#   code, only its children.
function(gps_node target)
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE ${ARGN})
endfunction()
