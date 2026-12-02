if(TARGET gps_core_contracts)
    return()
endif()

add_library(gps_core_contracts INTERFACE)
target_include_directories(gps_core_contracts INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/contracts)

add_library(GstPipeStudio::CoreContracts ALIAS gps_core_contracts)
