cmake_minimum_required(VERSION 3.21)
project(TGF VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

option(BUILD_SHARED_LIBS "Build tgf as a DLL / shared library" ON)
option(TGF_WERROR "Treat warnings as errors" OFF)
option(TGF_SANITIZE "Enable AddressSanitizer and UBSan (GCC/Clang)" OFF)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 $<$<BOOL:${TGF_WERROR}>:/WX>)
else()
  add_compile_options(-Wall -Wextra -Wpedantic $<$<BOOL:${TGF_WERROR}>:-Werror>)
endif()
if(TGF_SANITIZE AND NOT MSVC)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(tgf src/core/framebuffer.cpp)
target_include_directories(tgf PUBLIC include PRIVATE src)
target_compile_definitions(tgf PRIVATE TGF_BUILDING)
if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(tgf PUBLIC TGF_STATIC)
endif()

if(WIN32)
  target_sources(tgf PRIVATE
    src/platform/win32/window_win32.cpp
    src/render/renderer_cpu.cpp
    src/render/renderer_d3d11.cpp)
  target_compile_definitions(tgf PRIVATE UNICODE _UNICODE)
  target_link_libraries(tgf PRIVATE user32 gdi32 d3d11 dxgi)
endif()

include(CTest)

add_executable(tgf_bench bench/bench.cpp)
target_link_libraries(tgf_bench PRIVATE tgf)
if(WIN32)
  target_link_libraries(tgf_bench PRIVATE psapi)
  add_executable(tgf_showcase showcase/main.cpp)
  target_link_libraries(tgf_showcase PRIVATE tgf user32)
endif()

if(BUILD_TESTING)
  add_executable(tgf_tests tests/test_framebuffer.cpp)
  target_link_libraries(tgf_tests PRIVATE tgf)
  add_test(NAME framebuffer COMMAND tgf_tests)
  if(WIN32)
    add_test(NAME showcase_smoke COMMAND tgf_showcase --smoke)
  endif()
endif()
