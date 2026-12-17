cmake_minimum_required(VERSION 3.10)
project(snake_neon LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(snake_neon WIN32 snake_neon.cpp)

if(WIN32)
    target_link_libraries(snake_neon PRIVATE user32 gdi32)
endif()

if(MSVC)
    target_compile_options(snake_neon PRIVATE /W4 /EHsc)
else()
    target_compile_options(snake_neon PRIVATE -Wall -Wextra)
endif()
