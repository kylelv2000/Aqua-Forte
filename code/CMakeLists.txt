cmake_minimum_required(VERSION 3.10)
project(AquaForte VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# find necessary dependencies
find_package(CURL REQUIRED)
find_package(nlohmann_json 3.11.2 QUIET)
if(NOT nlohmann_json_FOUND)
  message(STATUS "nlohmann_json not found via find_package, will use FetchContent")
  include(FetchContent)
  FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.2/json.tar.xz)
  FetchContent_MakeAvailable(json)
endif()

# include directories
include_directories(include)

# source files
set(SOURCES
    src/main.cpp
    src/config.cpp
    src/smt_parser.cpp
    src/smt_solver.cpp
    src/llm_client.cpp
    src/engine.cpp
    src/special_point_constraint.cpp
    src/trigger_processor.cpp
)

# create executable
add_executable(aquaforte ${SOURCES})

# link libraries
target_link_libraries(aquaforte 
    ${CURL_LIBRARIES} 
    nlohmann_json::nlohmann_json
)

# compile options
target_compile_options(aquaforte PRIVATE 
    $<$<CONFIG:Debug>:-g -O0>
    $<$<CONFIG:Release>:-O3 -DNDEBUG>
)

# static link options (optional)
option(STATIC_BUILD "Build static executable" OFF)
if(STATIC_BUILD)
    set(CMAKE_EXE_LINKER_FLAGS "-static")
endif()

# install configuration
install(TARGETS aquaforte DESTINATION bin)

# test
enable_testing()
add_test(NAME basic_test COMMAND aquaforte --help) 
