# Only meaningful if all modules are part of the build.
if(TARGET flaci_automata AND TARGET flaci_grammars AND TARGET flaci_compilers
   AND TARGET flaci_regexp AND TARGET flaci_languages)
    foreach(name app online)
        add_executable(test_${name} test_${name}.cpp)
        target_link_libraries(test_${name} PRIVATE flaci_app Qt6::Test)
        add_test(NAME ${name} COMMAND test_${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
endif()
