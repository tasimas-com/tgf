cmake_minimum_required(VERSION 3.21)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
project(TGF VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

option(BUILD_SHARED_LIBS "Build tgf as a DLL / shared library" ON)
option(TGF_WERROR "Treat warnings as errors" OFF)
option(TGF_SANITIZE "Enable AddressSanitizer and UBSan (GCC/Clang)" OFF)
option(TGF_TSAN "Enable ThreadSanitizer (GCC/Clang)" OFF)
option(TGF_NO_SIMD "Use the scalar math fallback" OFF)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 $<$<BOOL:${TGF_WERROR}>:/WX>)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS) # getenv and fopen are portable
else()
  add_compile_options(-Wall -Wextra -Wpedantic $<$<BOOL:${TGF_WERROR}>:-Werror>)
endif()
if(TGF_SANITIZE AND NOT MSVC)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
endif()

if(TGF_TSAN AND NOT MSVC)
  add_compile_options(-fsanitize=thread)
  add_link_options(-fsanitize=thread)
endif()

if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 20)
  set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
  add_compile_options($<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>
    $<$<COMPILE_LANGUAGE:OBJCXX>:-Wno-unused-parameter>
    $<$<COMPILE_LANGUAGE:OBJCXX>:-Wno-deprecated-declarations>)
endif()
if(WIN32 OR APPLE)
  set(TGF_HAS_WINDOWS TRUE)
elseif(UNIX)
  find_package(X11)
  if(X11_FOUND)
    set(TGF_HAS_WINDOWS TRUE)
  else()
    message(WARNING "X11 development files not found: building TGF without windows. "
                    "Install them (sudo apt install libx11-dev) and configure again.")
  endif()
endif()

# One object library per module, all linked into the single tgf DLL/LIB.
add_library(tgf)
function(tgf_module name)
  add_library(tgf_${name} OBJECT ${ARGN})
  target_include_directories(tgf_${name} PUBLIC include PRIVATE src)
  target_compile_definitions(tgf_${name} PRIVATE TGF_BUILDING UNICODE _UNICODE)
  set_target_properties(tgf_${name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(NOT BUILD_SHARED_LIBS)
    target_compile_definitions(tgf_${name} PUBLIC TGF_STATIC)
  endif()
  target_sources(tgf PRIVATE $<TARGET_OBJECTS:tgf_${name}>)
endfunction()

tgf_module(core
  src/core/diagnostics.cpp src/core/errors.cpp src/core/framebuffer.cpp
  src/core/memory.cpp src/core/simd.cpp src/core/utf8.cpp)
if(NOT TGF_HAS_WINDOWS)
  target_sources(tgf_core PRIVATE src/core/present_none.cpp)
endif()
if(TGF_NO_SIMD)
  target_compile_definitions(tgf_core PRIVATE TGF_NO_SIMD)
endif()
if(WIN32)
  tgf_module(platform
    src/dialog/dialog.cpp
    src/dialog/font_data.cpp
    src/platform/win32/drag_drop.cpp
    src/platform/win32/message_box.cpp
    src/platform/win32/platform_win32.cpp
    src/platform/win32/window_win32.cpp)
  tgf_module(render src/render/renderer_cpu.cpp src/render/renderer_d3d11.cpp)
  target_compile_definitions(tgf_platform PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
  target_link_libraries(tgf PRIVATE user32 gdi32 d3d11 dxgi imm32 ole32 shell32 uuid)
elseif(APPLE)
  tgf_module(platform
    src/dialog/dialog.cpp
    src/dialog/font_data.cpp
    src/platform/cocoa/message_box.mm
    src/platform/cocoa/platform_cocoa.mm
    src/platform/cocoa/window_cocoa.mm)
  tgf_module(render src/render/renderer_cpu_mac.mm src/render/renderer_metal.mm)
  target_link_libraries(tgf PUBLIC "-framework Cocoa" "-framework Metal"
    "-framework QuartzCore" "-framework CoreGraphics" "-framework UniformTypeIdentifiers")
elseif(TGF_HAS_WINDOWS)
  tgf_module(platform
    src/dialog/dialog.cpp
    src/dialog/font_data.cpp
    src/platform/x11/clipboard_x11.cpp
    src/platform/x11/dnd_x11.cpp
    src/platform/x11/file_dialog_x11.cpp
    src/platform/x11/message_box_x11.cpp
    src/platform/x11/platform_x11.cpp
    src/platform/x11/window_x11.cpp)
  tgf_module(render src/render/renderer_cpu_x11.cpp src/render/renderer_gl.cpp)
  target_include_directories(tgf_platform PRIVATE ${X11_INCLUDE_DIR})
  target_include_directories(tgf_render PRIVATE ${X11_INCLUDE_DIR})
  target_link_libraries(tgf PUBLIC ${X11_LIBRARIES} ${CMAKE_DL_LIBS})
endif()

if(NOT MSVC) # keep the internal message box private: its test builds its own copy
  set_source_files_properties(src/dialog/dialog.cpp src/dialog/font_data.cpp
    PROPERTIES COMPILE_OPTIONS -fvisibility=hidden)
endif()

set_target_properties(tgf PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(tgf PUBLIC include)
if(NOT BUILD_SHARED_LIBS)
  target_compile_definitions(tgf PUBLIC TGF_STATIC)
endif()

include(CTest)

add_executable(tgf_bench bench/bench.cpp)
target_link_libraries(tgf_bench PRIVATE tgf)
if(TGF_HAS_WINDOWS)
  target_compile_definitions(tgf_bench PRIVATE TGF_HAS_WINDOWS)
endif()
find_package(Threads REQUIRED)
# Console self-check: run it on any computer to see what works.
add_executable(tgf_doctor tools/doctor.cpp)
target_link_libraries(tgf_doctor PRIVATE tgf Threads::Threads)
if(TGF_HAS_WINDOWS)
  target_compile_definitions(tgf_doctor PRIVATE TGF_HAS_WINDOWS)
  add_executable(tgf_showcase showcase/main.cpp)
  target_link_libraries(tgf_showcase PRIVATE tgf Threads::Threads)
endif()
if(WIN32)
  target_link_libraries(tgf_bench PRIVATE psapi)
  target_link_libraries(tgf_showcase PRIVATE user32)
endif()

if(BUILD_TESTING)
  # The message box is internal, so its test compiles the sources itself.
  add_executable(tgf_test_dialog tests/test_dialog.cpp src/dialog/dialog.cpp src/dialog/font_data.cpp)
  target_link_libraries(tgf_test_dialog PRIVATE tgf)
  target_include_directories(tgf_test_dialog PRIVATE src)
  add_test(NAME dialog COMMAND tgf_test_dialog)
  foreach(name framebuffer memory containers core errors)
    add_executable(tgf_test_${name} tests/test_${name}.cpp)
    target_link_libraries(tgf_test_${name} PRIVATE tgf Threads::Threads)
    add_test(NAME ${name} COMMAND tgf_test_${name})
  endforeach()
  set(tgf_tests framebuffer memory containers core errors dialog doctor)
  add_test(NAME doctor COMMAND tgf_doctor)
  if(TGF_HAS_WINDOWS)
    if(WIN32)
      add_executable(tgf_test_platform tests/test_platform.cpp)
      target_link_libraries(tgf_test_platform PRIVATE user32)
    elseif(APPLE)
      add_executable(tgf_test_platform tests/test_platform_mac.mm)
    else()
      add_executable(tgf_test_platform tests/test_platform_x11.cpp)
    endif()
    target_link_libraries(tgf_test_platform PRIVATE tgf Threads::Threads)
    add_test(NAME platform COMMAND tgf_test_platform)
    add_test(NAME showcase_smoke COMMAND tgf_showcase --smoke)
    list(APPEND tgf_tests platform showcase_smoke)
  endif()
  # Tests must never wait on an error dialog.
  set_tests_properties(${tgf_tests} PROPERTIES TIMEOUT 60 ENVIRONMENT TGF_NO_DIALOGS=1
    SKIP_RETURN_CODE 77) # window tests skip on Linux without a display
endif()
