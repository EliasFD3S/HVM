cmake_minimum_required(VERSION 3.24)
project(HVM LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Windows" OR NOT MSVC)
    message(FATAL_ERROR "HVM requires an x64 MSVC toolchain and a recent Windows SDK.")
endif()

add_library(hvm STATIC src/device.cpp)
target_compile_features(hvm PUBLIC cxx_std_20)
target_compile_definitions(hvm PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(hvm PUBLIC include)
target_link_libraries(hvm PUBLIC d3d12 dxgi)

add_executable(hvm_probe src/probe.cpp)
target_link_libraries(hvm_probe PRIVATE hvm)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/shaders/scan.hlsl" HVM_SCAN_SOURCE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS shaders/scan.hlsl)
configure_file(src/scan_source.h.in generated/scan_source.h @ONLY)
add_executable(hvm_bench src/benchmark.cpp)
target_include_directories(hvm_bench PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(hvm_bench PRIVATE hvm d3dcompiler)

foreach(target hvm hvm_probe hvm_bench)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
endforeach()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME hvm_shader_compile COMMAND hvm_bench --check-shader)
endif()
