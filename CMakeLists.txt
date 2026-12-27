# =============================================================================
#  CMakeLists.txt — build script for the Rustworks user interface
# =============================================================================
#
#  It makes a library, not a program: compiled code that a program puts into
#  itself. It draws with the Rustworks engine, so a program that uses it adds
#  both, the engine first:
#
#      add_subdirectory(libs/rustworks-engine)
#      add_subdirectory(libs/rustworks-ui)
#      target_link_libraries(myprogram PRIVATE rustworks_ui)
#
#  After that,  #include "ui/ui.h"  works everywhere in the program.
# =============================================================================
cmake_minimum_required(VERSION 3.24)

project(RustworksUi LANGUAGES CXX)

# The code is written in C++17, and a compiler that can't do that is refused.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The engine. Usually the program has added it already. If this folder is built on
# its own, the engine has to lie beside it.
if(NOT TARGET rustworks_engine)
  set(BESIDE ${CMAKE_CURRENT_SOURCE_DIR}/../rustworks-engine)
  if(NOT EXISTS ${BESIDE}/CMakeLists.txt)
    message(FATAL_ERROR "rustworks-ui needs the engine. Put the repository rustworks-engine beside this folder.")
  endif()
  add_subdirectory(${BESIDE} rustworks-engine)
endif()

# All files that the interface consists of. If you add a new .cpp file, add it here.
add_library(rustworks_ui STATIC
  ui/skin.cpp
  ui/ui.cpp
  ui/controls.cpp
  ui/lists.cpp
  ui/textedit.cpp
  ui/sketch.cpp
  ui/testpage.cpp
  ui/window_frame.cpp)

# PUBLIC means: also for those who use the library. PRIVATE: only for itself.
target_include_directories(rustworks_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rustworks_ui PUBLIC rustworks_engine)

# Where the pictures of the interface are, and where the test page finds the
# program's textures.
target_compile_definitions(rustworks_ui PRIVATE
  RUSTWORKS_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
  RUSTWORKS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# Have the compiler warn about anything that looks suspicious.
if(MSVC)
  target_compile_options(rustworks_ui PRIVATE /W4)
else()
  target_compile_options(rustworks_ui PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
