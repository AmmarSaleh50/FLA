cmake_minimum_required(VERSION 3.21)
project(fla VERSION 1.0.0 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# A subset can be chosen while working on a single module.
set(FLACI_MODULES "automata;grammars;regexp;languages" CACHE STRING "Modules to build")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Svg Test)

function(flaci_library name directory)
    file(GLOB sources CONFIGURE_DEPENDS ${directory}/*.cpp ${directory}/*.h)
    add_library(${name} STATIC ${sources})
    target_include_directories(${name} PUBLIC src)
    target_link_libraries(${name} PUBLIC ${ARGN})
    target_compile_options(${name} PRIVATE -Wall -Wextra)
endfunction()

flaci_library(flaci_core src/core Qt6::Core)
target_sources(flaci_core PRIVATE resources/flaci.qrc)
flaci_library(flaci_gui src/gui flaci_core Qt6::Widgets Qt6::Svg)

flaci_library(flaci_app src/app flaci_gui)
get_target_property(app_sources flaci_app SOURCES)
list(FILTER app_sources EXCLUDE REGEX "/main\\.cpp$")
set_property(TARGET flaci_app PROPERTY SOURCES ${app_sources})
qt_add_executable(fla WIN32 MACOSX_BUNDLE MANUAL_FINALIZATION src/app/main.cpp)
if(WIN32) # the icon has its own target because windres fails on include directories with spaces
    add_library(flaci_icon OBJECT resources/flaci.rc)
    set_target_properties(flaci_icon PROPERTIES AUTOMOC OFF AUTORCC OFF LINKER_LANGUAGE CXX)
    target_sources(fla PRIVATE $<TARGET_OBJECTS:flaci_icon>)
endif()
target_link_libraries(fla PRIVATE flaci_app)
target_compile_definitions(fla PRIVATE FLA_VERSION="${PROJECT_VERSION}")
if(UNIX AND NOT APPLE)
    set_target_properties(fla PROPERTIES INSTALL_RPATH "$ORIGIN/../lib") # the installed Qt libraries
endif()
foreach(module IN LISTS FLACI_MODULES)
    file(GLOB module_sources CONFIGURE_DEPENDS src/modules/${module}/*.cpp)
    if(module_sources)
        flaci_library(flaci_${module} src/modules/${module} flaci_gui)
        target_link_libraries(flaci_app PUBLIC flaci_${module})
        string(TOUPPER ${module} upper)
        target_compile_definitions(flaci_app PRIVATE FLACI_HAS_${upper})
    endif()
endforeach()

enable_testing()
add_subdirectory(tests/core)
foreach(part automata grammars regexp languages app)
    if(TARGET flaci_${part} AND EXISTS ${CMAKE_SOURCE_DIR}/tests/${part}/CMakeLists.txt)
        add_subdirectory(tests/${part})
    endif()
endforeach()

# cmake --install build --prefix dist   copies the program with the Qt libraries it needs
include(GNUInstallDirs)
# the deployment script of Qt needs an absolute path
install(CODE [[get_filename_component(CMAKE_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}" ABSOLUTE)]])
install(TARGETS fla BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
qt_finalize_target(fla) # collects the plugins to install
if(WIN32) # the script of qt_generate_deploy_app_script fails in directories with spaces
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.7) # without files that FLA does not use, e.g. the network module
        set(deploy_options "DEPLOY_TOOL_OPTIONS --skip-plugin-types generic,networkinformation,tls --no-opengl-sw --no-system-d3d-compiler")
    endif()
    qt_generate_deploy_script(TARGET fla OUTPUT_SCRIPT deploy_script
        CONTENT "qt_deploy_runtime_dependencies(EXECUTABLE \"$<TARGET_FILE:fla>\" GENERATE_QT_CONF ${deploy_options})")
else()
    qt_generate_deploy_app_script(TARGET fla OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
endif()
install(SCRIPT ${deploy_script})
install(FILES LICENSE THIRD_PARTY.md README.md DESTINATION .)
install(DIRECTORY licenses DESTINATION .)
