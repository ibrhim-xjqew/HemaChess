cmake_minimum_required(VERSION 3.20)
project(HemaChess CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS src/*.cpp)

if(EMSCRIPTEN)
  # Browser build (emcmake cmake -S . -B build-web): web/engine/hemachess.js + .wasm,
  # loaded by the page's Web Worker. Single-threaded; searches run synchronously.
  set(CMAKE_CXX_FLAGS_RELEASE "-O3 -msimd128 -DNDEBUG")
  add_executable(hemachess ${ENGINE_SOURCES})
  target_link_options(hemachess PRIVATE -O3 -sMODULARIZE=1 -sEXPORT_NAME=HemaChess
    -sEXPORTED_FUNCTIONS=_main,_hema_command -sEXPORTED_RUNTIME_METHODS=ccall
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 -sSTACK_SIZE=8388608 -sEXIT_RUNTIME=0 -sENVIRONMENT=worker)
  set_target_properties(hemachess PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/web/engine)
  return()
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

# Static link so the .exe runs outside the MinGW shell (Cute Chess, fastchess).
add_link_options(-static)

add_executable(hemachess ${ENGINE_SOURCES})
find_package(Threads REQUIRED)
target_link_libraries(hemachess PRIVATE Threads::Threads)

enable_testing()
add_test(NAME perft_suite COMMAND hemachess perftsuite)
