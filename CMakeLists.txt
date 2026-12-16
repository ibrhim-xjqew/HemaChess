cmake_minimum_required(VERSION 3.20)
project(HemaChess CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

# Static link so the .exe runs outside the MinGW shell (Cute Chess, fastchess).
add_link_options(-static)

file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_executable(hemachess ${ENGINE_SOURCES})
find_package(Threads REQUIRED)
target_link_libraries(hemachess PRIVATE Threads::Threads)

enable_testing()
add_test(NAME perft_suite COMMAND hemachess perftsuite)
