# The diagrams are run with the real generator and compiler editor.
if(TARGET flaci_vcc)
    foreach(name difftest test_compilers)
        add_executable(compilers_${name} ${name}.cpp)
        target_link_libraries(compilers_${name} PRIVATE flaci_compilers Qt6::Test)
        target_compile_options(compilers_${name} PRIVATE -Wall -Wextra)
        add_test(NAME compilers_${name} COMMAND compilers_${name})
        set_tests_properties(compilers_${name} PROPERTIES ENVIRONMENT
            "FLACI_FIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures.json;QT_QPA_PLATFORM=offscreen")
    endforeach()
endif()
