add_executable(test_languages test_languages.cpp)
target_link_libraries(test_languages PRIVATE flaci_languages Qt6::Test)
add_test(NAME languages COMMAND test_languages)
set_tests_properties(languages PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
