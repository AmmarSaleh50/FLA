add_executable(flaci_difftest difftest.cpp)
target_link_libraries(flaci_difftest PRIVATE flaci_core)
add_test(NAME core_matches_original COMMAND flaci_difftest ${CMAKE_CURRENT_SOURCE_DIR}/fixtures.json)

add_executable(test_storage test_storage.cpp)
target_link_libraries(test_storage PRIVATE flaci_core Qt6::Test)
add_test(NAME storage COMMAND test_storage)
