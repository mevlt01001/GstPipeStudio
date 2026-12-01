set(GPS_TEST_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(GPS_FIXTURES ${CMAKE_CURRENT_SOURCE_DIR}/fixtures)

# Colocated module unit tests
if("unit" IN_LIST GPS_TEST_DIRS AND EXISTS ${GPS_ROOT}/src/pipeline/tests/CMakeLists.txt)
    add_subdirectory(${GPS_ROOT}/src/pipeline/tests ${CMAKE_BINARY_DIR}/src/pipeline/tests)
endif()
if("engine" IN_LIST GPS_TEST_DIRS AND EXISTS ${GPS_ROOT}/src/engine/tests/CMakeLists.txt)
    add_subdirectory(${GPS_ROOT}/src/engine/tests ${CMAKE_BINARY_DIR}/src/engine/tests)
endif()
if("application" IN_LIST GPS_TEST_DIRS AND EXISTS ${GPS_ROOT}/src/app/tests/CMakeLists.txt)
    add_subdirectory(${GPS_ROOT}/src/app/tests ${CMAKE_BINARY_DIR}/src/app/tests)
endif()
if("gui" IN_LIST GPS_TEST_DIRS AND EXISTS ${GPS_ROOT}/src/gui/tests/CMakeLists.txt)
    add_subdirectory(${GPS_ROOT}/src/gui/tests ${CMAKE_BINARY_DIR}/src/gui/tests)
endif()

# Cross-layer integration/CLI/DeepStream test groups
foreach(dir ${GPS_TEST_DIRS})
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${dir}/CMakeLists.txt)
        add_subdirectory(${dir})
    endif()
endforeach()
