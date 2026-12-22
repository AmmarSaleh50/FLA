add_executable(flaci_generatortest generatortest.cpp)
target_link_libraries(flaci_generatortest PRIVATE flaci_generator Qt6::Test)
target_compile_options(flaci_generatortest PRIVATE -Wall -Wextra)
add_test(NAME generator_matches_original COMMAND flaci_generatortest)
set_tests_properties(generator_matches_original PROPERTIES ENVIRONMENT
    "FLACI_FIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures.json;QT_QPA_PLATFORM=offscreen")
