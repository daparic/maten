cmake_minimum_required(VERSION 3.16)
project(maten LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(maten
    src/main.cpp
    src/bitboard.cpp
    src/position.cpp
    src/movegen.cpp
    src/search.cpp
    src/notation.cpp
    src/database.cpp
)

find_package(SQLite3 REQUIRED)
target_link_libraries(maten PRIVATE SQLite::SQLite3)

target_include_directories(maten PRIVATE src)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(maten PRIVATE -O2 -Wall -Wextra)
elseif(MSVC)
    target_compile_options(maten PRIVATE /O2 /W3)
endif()
