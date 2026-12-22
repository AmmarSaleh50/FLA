add_executable(test_derivation test_derivation.cpp)
target_link_libraries(test_derivation PRIVATE flaci_grammars Qt6::Test)
target_compile_options(test_derivation PRIVATE -Wall -Wextra)
add_test(NAME grammars_match_original COMMAND test_derivation)
set_tests_properties(grammars_match_original PROPERTIES ENVIRONMENT
    "FLACI_FIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures.json;QT_QPA_PLATFORM=offscreen")

add_executable(test_grammareditor test_grammareditor.cpp)
target_link_libraries(test_grammareditor PRIVATE flaci_grammars Qt6::Test)
target_compile_options(test_grammareditor PRIVATE -Wall -Wextra)
add_test(NAME grammar_editor COMMAND test_grammareditor)
set_tests_properties(grammar_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
