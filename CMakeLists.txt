cmake_minimum_required(VERSION 3.16)
project(effective_mobile_random_list LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(effective_mobile_random_list
    src/main.cpp
)

if(MSVC)
    target_compile_options(effective_mobile_random_list PRIVATE /W4 /permissive-)
else()
    target_compile_options(effective_mobile_random_list PRIVATE -Wall -Wextra -Wpedantic)
endif()
