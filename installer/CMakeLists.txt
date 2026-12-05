cmake_minimum_required(VERSION 3.24)
project(AerisFPVSetup LANGUAGES CXX RC)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Windows x64 required")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(payload "${CMAKE_CURRENT_BINARY_DIR}/payload")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    package.py "${AERIS_RELEASE_DIRECTORY}/AerisFPV.exe"
    "${AERIS_RELEASE_DIRECTORY}/build-manifest.json"
    "${AERIS_RELEASE_DIRECTORY}/THIRD_PARTY_NOTICES.md"
    "${AERIS_RELEASE_DIRECTORY}/frida-COPYING"
    "${AERIS_RELEASE_DIRECTORY}/nlohmann-LICENSE.MIT")
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/package.py" "${AERIS_RELEASE_DIRECTORY}" "${payload}"
    COMMAND_ERROR_IS_FATAL ANY)

add_executable(AerisFPV-Setup WIN32 main.cpp "${payload}/payload.rc")
add_executable(AerisFPV-Setup-fixture WIN32 main.cpp "${payload}/payload.rc")
target_compile_definitions(AerisFPV-Setup-fixture PRIVATE AERIS_SETUP_FIXTURE)
foreach(target AerisFPV-Setup AerisFPV-Setup-fixture)
    target_compile_definitions("${target}" PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options("${target}" PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4;/EHsc;/utf-8>")
    target_include_directories("${target}" PRIVATE "${payload}")
    target_link_libraries("${target}" PRIVATE cabinet bcrypt shell32 ole32 user32 uuid)
endforeach()

enable_testing()
add_test(NAME setup_install_update_and_repair
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_setup.py"
        "$<TARGET_FILE:AerisFPV-Setup-fixture>" "${AERIS_RELEASE_DIRECTORY}" "${CMAKE_CURRENT_BINARY_DIR}")
