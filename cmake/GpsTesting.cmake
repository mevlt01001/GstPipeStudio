# GpsTesting.cmake – test helpers shared by every test folder.

# gps_test_covers(<test> <target>...) – the targets a test exercises when its command is not one of them (a python
# driver, a script). scripts/affected_tests.py reads these labels ("covers:<target>") to know which tests a change
# reaches; a test whose command is a built target needs none.
function(gps_test_covers test)
    get_test_property(${test} LABELS labels)
    if(NOT labels)
        set(labels "")
    endif()
    foreach(target ${ARGN})
        list(APPEND labels "covers:${target}")
    endforeach()
    set_tests_properties(${test} PROPERTIES LABELS "${labels}")
endfunction()
