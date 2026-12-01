cmake_minimum_required(VERSION 3.16)
project(TCP_server CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)        

add_executable(server server.cpp)

target_compile_definitions(server PRIVATE _POSIX_C_SOURCE=200809L)

target_compile_options(server PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow -Wconversion
)

target_link_libraries(server PRIVATE pthread)