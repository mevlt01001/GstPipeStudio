# Application unit tests: links ONLY gps_application + Qt6::Test (no Qt6::Widgets / gps_gui).
if(TARGET gps_application)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    set(CMAKE_AUTOMOC ON)
    add_executable(application_test application_test.cpp)
    target_link_libraries(application_test PRIVATE gps_application Qt6::Test)
    target_compile_definitions(application_test PRIVATE
        GPS_AGENT_PLUGIN_DIR="${GPS_ROOT}/agent_plugin/gstpipestudio")
    if(TARGET GpsRuntimeSdk::Runtime)
        target_link_libraries(application_test PRIVATE GpsRuntimeSdk::Runtime)
        target_compile_definitions(application_test PRIVATE GPS_HAS_RUNTIME_SDK=1)
    endif()
    add_test(NAME application.unit COMMAND application_test)
    set_tests_properties(application.unit PROPERTIES LABELS application TIMEOUT 60)

    if(TARGET gps_gstreamer)
        add_executable(executionbackend_contract_test executionbackend_contract_test.cpp)
        target_link_libraries(executionbackend_contract_test PRIVATE gps_application gps_gstreamer gps_pipeline gps_gstreamer_build_element Qt6::Test)
        target_include_directories(executionbackend_contract_test PRIVATE ${GPS_ROOT}/pipeline/pipeline/tests)
        add_test(NAME contract.execution_backend COMMAND executionbackend_contract_test)
        set_tests_properties(contract.execution_backend PROPERTIES LABELS "contract;application;engine;unit" TIMEOUT 60
            ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_ROOT}/gui/tests/fake")
        gps_test_covers(contract.execution_backend gps_pipeline_pipeline gps_gstreamer gps_studio_documents_document_validation_execute)
    endif()

    add_executable(savetarget_contract_test savetarget_contract_test.cpp)
    target_link_libraries(savetarget_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(savetarget_contract_test PRIVATE ${GPS_ROOT}/studio/savetarget/tests)
    add_test(NAME contract.save_target COMMAND savetarget_contract_test)
    set_tests_properties(contract.save_target PROPERTIES LABELS "contract;application" TIMEOUT 60)
    gps_test_covers(contract.save_target gps_studio_savetarget gps_studio_projecttarget gps_studio_templates)

    add_executable(componentprovider_contract_test componentprovider_contract_test.cpp)
    target_link_libraries(componentprovider_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(componentprovider_contract_test PRIVATE
        ${GPS_ROOT}/studio/componentcatalog/tests
        ${GPS_ROOT}/studio/componentdocuments/tests
        ${GPS_ROOT}/studio/componentlibrary/tests)
    add_test(NAME contract.component_provider COMMAND componentprovider_contract_test)
    set_tests_properties(contract.component_provider PROPERTIES LABELS "contract;application" TIMEOUT 60)
    gps_test_covers(contract.component_provider
        gps_studio_componentcatalog gps_studio_componentdocuments gps_studio_componentlibrary
        gps_studio_templates gps_studio_plugins)

    add_executable(mcptool_contract_test mcptool_contract_test.cpp)
    target_link_libraries(mcptool_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(mcptool_contract_test PRIVATE ${GPS_ROOT}/studio/mcptool/tests)
    add_test(NAME contract.mcp_tool COMMAND mcptool_contract_test)
    set_tests_properties(contract.mcp_tool PROPERTIES LABELS "contract;application" TIMEOUT 60
        ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_ROOT}/gui/tests/fake")
    gps_test_covers(contract.mcp_tool gps_studio_mcptool gps_studio_agents_tools gps_studio_agents_tools_catalog
        gps_studio_agents_tools_pipeline gps_studio_agents_tools_plugins gps_studio_agents_tools_export)

    add_executable(action_contract_test action_contract_test.cpp)
    target_link_libraries(action_contract_test PRIVATE gps_studio_documents_document_actions gps_pipeline Qt6::Test)
    target_include_directories(action_contract_test PRIVATE ${GPS_ROOT}/pipeline/pipeline/tests)
    add_test(NAME contract.action COMMAND action_contract_test)
    set_tests_properties(contract.action PROPERTIES LABELS "contract;unit;application" TIMEOUT 60)
    gps_test_covers(contract.action gps_pipeline_pipeline gps_studio_documents_document_actions)

    add_executable(documentcontext_contract_test documentcontext_contract_test.cpp)
    target_link_libraries(documentcontext_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(documentcontext_contract_test PRIVATE ${GPS_ROOT}/studio/documents/document/tests)
    add_test(NAME contract.document_context COMMAND documentcontext_contract_test)
    set_tests_properties(contract.document_context PROPERTIES LABELS "contract;application" TIMEOUT 60
        ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_ROOT}/gui/tests/fake")
    gps_test_covers(contract.document_context gps_studio gps_studio_documents_document)

    add_executable(mcpdocument_contract_test mcpdocument_contract_test.cpp)
    target_link_libraries(mcpdocument_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(mcpdocument_contract_test PRIVATE ${GPS_ROOT}/studio/mcptool/tests)
    add_test(NAME contract.mcp_document COMMAND mcpdocument_contract_test)
    set_tests_properties(contract.mcp_document PROPERTIES LABELS "contract;application" TIMEOUT 60
        ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_ROOT}/gui/tests/fake")
    gps_test_covers(contract.mcp_document gps_studio_mcptool gps_studio_documents_document)

    add_executable(elementcatalog_contract_test elementcatalog_contract_test.cpp)
    target_link_libraries(elementcatalog_contract_test PRIVATE gps_application Qt6::Test)
    target_include_directories(elementcatalog_contract_test PRIVATE ${GPS_ROOT}/studio/elementcatalog/tests)
    add_test(NAME contract.element_catalog COMMAND elementcatalog_contract_test)
    set_tests_properties(contract.element_catalog PROPERTIES LABELS "contract;application" TIMEOUT 60
        ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;GPS_BIN_DIR=${GPS_ROOT}/gui/tests/fake")
    gps_test_covers(contract.element_catalog gps_studio_elementcatalog gps_studio_catalog)
endif()
