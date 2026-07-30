cmake_minimum_required(VERSION 3.16)

project(Mars2000ImportCore
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(Mars2000ImportCore STATIC
    src/Ma2Database.cpp
    src/Ma2Reader.cpp
    src/Ma2SectionParser.cpp
    src/Ma2Validator.cpp
    src/SectionGeometryBuilder.cpp
    src/ShellBuildPlanBuilder.cpp
)

target_include_directories(Mars2000ImportCore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(Mars2000ImportCore PUBLIC /utf-8)
    target_compile_definitions(Mars2000ImportCore PRIVATE
        _CRT_SECURE_NO_WARNINGS
        _CRT_NON_CONFORMING_SWPRINTFS
    )
endif()

add_executable(ma2_summary
    examples/ma2_summary.cpp
)

target_link_libraries(ma2_summary
    PRIVATE
        Mars2000ImportCore
)
