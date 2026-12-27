
cmake_minimum_required(VERSION 3.20)

project(SeaOfPoems LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 불필요한 Crow 기능 비활성화
set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CROW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CROW_ENABLE_SSL OFF CACHE BOOL "" FORCE)
set(CROW_ENABLE_COMPRESSION OFF CACHE BOOL "" FORCE)

# SQLite 및 스레드
find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)

# Crow 자동 다운로드
include(FetchContent)

FetchContent_Declare(
    Crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG v1.2.1.2
)

FetchContent_MakeAvailable(Crow)

# 실행 파일
add_executable(main main.cpp)

target_link_libraries(main PRIVATE
    Crow::Crow
    SQLite::SQLite3
    Threads::Threads
)

if(MSVC)
    target_compile_options(main PRIVATE /utf-8)
endif()
