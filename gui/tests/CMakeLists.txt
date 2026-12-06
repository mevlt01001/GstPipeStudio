# GUI tests: Qt Test, offscreen, against the fake helpers in fake/ (python scripts with the JSON of SPEC 7).
find_package(Qt6 REQUIRED COMPONENTS Test Widgets)
set(CMAKE_AUTOMOC ON)

set(GPS_FAKE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/fake)
set(GPS_SHOT_DIR ${CMAKE_BINARY_DIR}/report/screenshots)
# The tests' own temp and XDG data folders, side by side: what they move to the trash lands in their own trash, never
# the user's (Qt trashes a file only within its own file system, so the two must share one).
set(GPS_TEST_HOME ${CMAKE_BINARY_DIR}/test-home)
file(MAKE_DIRECTORY ${GPS_TEST_HOME}/tmp ${GPS_TEST_HOME}/data)
set(GPS_TEST_HOME_ENV "TMPDIR=${GPS_TEST_HOME}/tmp;XDG_DATA_HOME=${GPS_TEST_HOME}/data")

function(gps_gui_test name)
    add_executable(${name} ${name}.cpp)
    # capslabel is a part of linkitem: the tests that check it link it directly.
    target_link_libraries(${name} PRIVATE gps_gui gps_gui_document_canvas_link_capslabel Qt6::Test)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${name} PRIVATE GPS_SHOT_DIR="${GPS_SHOT_DIR}"
        GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")
    add_test(NAME gui.${name} COMMAND ${name})
    set_tests_properties(gui.${name} PROPERTIES LABELS gui TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_FAKE_DIR};QT_QPA_FONTDIR=/usr/share/fonts/truetype/dejavu;${GPS_TEST_HOME_ENV}")
endfunction()

gps_gui_test(controller_test)
gps_gui_test(widgets_test)
gps_gui_test(screens_test)
gps_gui_test(ux_test)
gps_gui_test(support_test)
gps_gui_test(layout_test)
gps_gui_test(real_tools_test)  # needs the real helpers: it gets their folder from this build

add_executable(brand_test brand_test.cpp)
target_link_libraries(brand_test PRIVATE gps_gui_base_brand Qt6::Test)
add_test(NAME gui.brand_test COMMAND brand_test)
set_tests_properties(gui.brand_test PROPERTIES LABELS gui TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
gps_test_covers(gui.brand_test gps_gui_base_brand)

add_executable(projectsection_test projectsection_test.cpp)
target_link_libraries(projectsection_test PRIVATE gps_gui Qt6::Test)
add_test(NAME gui.projectsection_test COMMAND projectsection_test)
set_tests_properties(gui.projectsection_test PROPERTIES LABELS gui TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
gps_test_covers(gui.projectsection_test gps_gui_explorer_base_source gps_gui_explorer)

add_executable(explorersource_contract_test explorersource_contract_test.cpp)
target_link_libraries(explorersource_contract_test PRIVATE gps_gui Qt6::Test)
target_include_directories(explorersource_contract_test PRIVATE ${GPS_ROOT}/gui/explorer/base/source/tests)
add_test(NAME contract.explorer_source COMMAND explorersource_contract_test)
set_tests_properties(contract.explorer_source PROPERTIES LABELS "contract;gui" TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_FAKE_DIR}")
gps_test_covers(contract.explorer_source gps_gui_explorer_base_source)

add_executable(drawerpage_contract_test drawerpage_contract_test.cpp)
target_link_libraries(drawerpage_contract_test PRIVATE gps_gui Qt6::Test)
target_include_directories(drawerpage_contract_test PRIVATE ${GPS_ROOT}/gui/document/drawer/base/frame/tests)
add_test(NAME contract.drawer_page COMMAND drawerpage_contract_test)
set_tests_properties(contract.drawer_page PROPERTIES LABELS "contract;gui" TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_FAKE_DIR}")
gps_test_covers(contract.drawer_page gps_gui_document_drawer_base_frame gps_gui_document_drawer_caps
    gps_gui_document_drawer_newtemplate gps_gui_document_drawer_picker gps_gui_document_drawer_properties
    gps_gui_document_drawer_templateparams)
if(TARGET gps-update AND TARGET gps-inspect AND TARGET gps-run AND TARGET gps-import)
    add_dependencies(real_tools_test gps-update gps-inspect gps-run gps-import)
    set_property(TEST gui.real_tools_test APPEND PROPERTY ENVIRONMENT "GPS_REAL_BIN_DIR=$<TARGET_FILE_DIR:gps-update>")
endif()

if(TARGET gps_element_sdk_plugin AND TARGET gps-inspect AND TARGET gps-update)
    add_library(gps_reload_test_plugin MODULE "${GPS_ROOT}/sdk/element/examples/simplethreshold.cpp")
    set_target_properties(gps_reload_test_plugin PROPERTIES OUTPUT_NAME gstsimplethreshold LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(gps_reload_test_plugin PRIVATE gps_element_sdk_plugin)
    add_dependencies(controller_test gps_reload_test_plugin gps-inspect gps-update)
    set_property(TEST gui.controller_test APPEND PROPERTY ENVIRONMENT
        "GPS_RELOAD_TEST_PLUGIN=$<TARGET_FILE:gps_reload_test_plugin>" "GPS_REAL_BIN_DIR=$<TARGET_FILE_DIR:gps-inspect>")
endif()

# Maintainer-only capture of a real, hardware-free feature walkthrough. Not a CI test.
if(TARGET gps-monitor)
    add_executable(demo_capture demo_capture.cpp)
    target_link_libraries(demo_capture PRIVATE gps_gui Qt6::Test)
    target_include_directories(demo_capture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(demo_capture PRIVATE GPS_SHOT_DIR="${GPS_SHOT_DIR}"
        GPS_ELEMENT_SDK_BUILD_DIR="${GPS_ELEMENT_SDK_BUILD_DIR}")
    add_dependencies(demo_capture gps-inspect gps-update gps-monitor)
endif()

# Real tools + real GStreamer (needs GstEngine and tools in the build)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/integration/CMakeLists.txt)
    add_subdirectory(integration)
endif()
