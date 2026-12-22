add_executable(test_regexp test_regexp.cpp)
target_link_libraries(test_regexp PRIVATE flaci_regexp Qt6::Test)
add_test(NAME regexp COMMAND test_regexp)
set_tests_properties(regexp PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
