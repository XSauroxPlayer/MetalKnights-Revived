cmake_minimum_required(VERSION 3.24)
project(metal_knights_revived C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Our winmm.dll: goes next to Metal98.exe, which loads it from its own folder.
add_library(winmm SHARED src/main.c src/registry.c src/help.c src/patch.c src/dialogs.c src/log.c src/winmm_fwd.c src/winmm.def)
target_compile_definitions(winmm PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_compile_options(winmm PRIVATE /W3 /utf-8)
target_link_libraries(winmm PRIVATE advapi32 shell32 user32 gdi32)
