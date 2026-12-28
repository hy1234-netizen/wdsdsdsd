
cmake_minimum_required(VERSION 3.20)

project(SeaOfPoems LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Crow CONFIG REQUIRED)
find_package(PostgreSQL REQUIRED)

add_executable(main main.cpp)

target_link_libraries(main PRIVATE
    Crow::Crow
    PostgreSQL::PostgreSQL
)
