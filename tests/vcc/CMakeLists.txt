add_executable(flaci_vcctest vcctest.cpp)
target_link_libraries(flaci_vcctest PRIVATE flaci_vcc Qt6::Test)
target_compile_options(flaci_vcctest PRIVATE -Wall -Wextra)
add_test(NAME compiler_editor COMMAND flaci_vcctest)
set_tests_properties(compiler_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Shows the editor with an example (or a definition from a JSON file); see vccdemo.cpp for the options.
add_executable(flaci_vccdemo vccdemo.cpp)
target_link_libraries(flaci_vccdemo PRIVATE flaci_vcc)
target_compile_options(flaci_vccdemo PRIVATE -Wall -Wextra)
