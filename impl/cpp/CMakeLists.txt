cmake_minimum_required(VERSION 3.24)

project(Madf LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
option(MADF_BUILD_TESTS "Build the Madf unit tests" ${PROJECT_IS_TOP_LEVEL})

# Reading a number with the "C" locale depends on the C library of the operating system.
if(WIN32)
    set(cnumber_os_source MadfCNumber_Windows.cpp)
elseif(APPLE)
    set(cnumber_os_source MadfCNumber_MacOS.cpp)
else()
    set(cnumber_os_source MadfCNumber_Linux.cpp)
endif()

add_library(Madf STATIC
    MadfBlock.h MadfBlock.cpp
    MadfChars.h
    MadfCNumber.h ${cnumber_os_source}
    MadfParser.h MadfParser.cpp
    MadfSerializer.h MadfSerializer.cpp
    MadfTokenizer.h MadfTokenizer.cpp
    MadfWriter.h MadfWriter.cpp)
target_include_directories(Madf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(Madf PUBLIC cxx_std_20)
set_target_properties(Madf PROPERTIES FOLDER "libs")

if(MADF_BUILD_TESTS AND BUILD_TESTING)
    if(NOT TARGET Catch2::Catch2WithMain)
        set(CMAKE_CXX_STANDARD 20) # Catch2 must compile its std::string_view support.
        include(FetchContent)
        FetchContent_Declare(Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG        v3.9.1
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(Catch2)
        list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    endif()
    add_subdirectory(tests)
endif()

foreach(target Madf madf_tests)
    if(TARGET ${target})
        set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
            target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()
endforeach()
