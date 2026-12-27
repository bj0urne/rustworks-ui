# =============================================================================
#  CMakeLists.txt — build script for Rustworks UI
# =============================================================================
#
#  It makes libraries, not programs: compiled code that a program puts into itself.
#
#    rustworks_ui          the interface. It draws on any "canvas" (see ui/canvas.h)
#    rustworks_ui_opengl   the same, with a ready-made canvas for OpenGL
#
#  A program uses it with two lines in its own CMakeLists.txt:
#
#      add_subdirectory(libs/rustworks-ui)
#      target_link_libraries(myprogram PRIVATE rustworks_ui_opengl)
#
#  After that,  #include "ui/ui.h"  works everywhere in the program.
#
#  If this folder is built on its own, it also makes the two programs in examples/.
# =============================================================================
cmake_minimum_required(VERSION 3.24)

project(RustworksUi LANGUAGES CXX)

# The code is written in C++17, and a compiler that can't do that is refused.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RUSTWORKS_UI_EXAMPLES "Build the programs in examples/" ${PROJECT_IS_TOP_LEVEL})

# What is found below may also be used by the program, and not only in this file.
set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL TRUE)

# GLFW opens windows and tells us about keys and the mouse, on any system. If the program
# has it already, use that one. Otherwise look for an installed one, and if there's none,
# get its source code and build it too.
if(NOT TARGET glfw)
  find_package(glfw3 3.3 QUIET)
  if(NOT glfw3_FOUND)
    message(STATUS "GLFW not found on this system - downloading it with FetchContent")
    include(FetchContent)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
      GIT_REPOSITORY https://github.com/glfw/glfw.git
      GIT_TAG        3.4)
    FetchContent_MakeAvailable(glfw)
  endif()
endif()

# All files that the interface consists of. If you add a new .cpp file, add it here.
add_library(rustworks_ui STATIC
  ui/skin.cpp
  ui/ui.cpp
  ui/controls.cpp
  ui/lists.cpp
  ui/textedit.cpp
  ui/sketch.cpp
  ui/png.cpp
  ui/testpage.cpp
  ui/window_frame.cpp)

# PUBLIC means: also for those who use the library. PRIVATE: only for itself.
target_include_directories(rustworks_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rustworks_ui PUBLIC glfw)

# Where the pictures of the interface are, if the program has none of its own.
target_compile_definitions(rustworks_ui PRIVATE RUSTWORKS_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# Visual Studio's compiler needs three things explained:
#   /utf-8                    our files are written in UTF-8, like everywhere else
#   _CRT_SECURE_NO_WARNINGS   don't warn about standard functions such as fopen
#   NOMINMAX                  keep Windows' own "min" and "max" out of our code
# The other options have the compiler warn about anything that looks suspicious.
if(MSVC)
  target_compile_options(rustworks_ui PUBLIC /utf-8 PRIVATE /W4)
  target_compile_definitions(rustworks_ui PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(rustworks_ui PRIVATE -Wall -Wextra)
endif()

# The canvas for OpenGL is a library of its own, so that programs with other graphics don't
# need OpenGL. It's only made if somebody uses it.
find_package(OpenGL QUIET)
if(OpenGL_FOUND)
  add_library(rustworks_ui_opengl STATIC EXCLUDE_FROM_ALL ui/gl_canvas.cpp)
  target_link_libraries(rustworks_ui_opengl PUBLIC rustworks_ui OpenGL::GL)
endif()

if(RUSTWORKS_UI_EXAMPLES)
  add_executable(rustworks_ui_hello examples/hello.cpp)
  target_link_libraries(rustworks_ui_hello PRIVATE rustworks_ui_opengl)
  add_executable(rustworks_ui_demo examples/demo.cpp)
  target_link_libraries(rustworks_ui_demo PRIVATE rustworks_ui_opengl)
  target_compile_definitions(rustworks_ui_demo PRIVATE _CRT_SECURE_NO_WARNINGS DEMO_PICTURES="${CMAKE_CURRENT_SOURCE_DIR}/assets/ui")
endif()
