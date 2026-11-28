cmake_minimum_required(VERSION 3.16)
project(Backrooms LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# GLFW from vendored source
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw-src/glfw-3.4 glfw_build)

add_executable(backrooms
    src/main.cpp
    third_party/glad/src/glad.c
)

target_include_directories(backrooms PRIVATE
    third_party/glad/include
    third_party/glm/glm
    src
)

target_link_libraries(backrooms PRIVATE glfw)
if(WIN32)
    target_link_libraries(backrooms PRIVATE opengl32)
endif()

# 源码含 UTF-8 中文注释,MSVC 默认按 936 代码页读会解析失败
if(MSVC)
    target_compile_options(backrooms PRIVATE /utf-8)
endif()

# 着色器必须在运行时从磁盘读取,构建后复制到 exe 同级目录
add_custom_command(TARGET backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/shaders
        $<TARGET_FILE_DIR:backrooms>/shaders
    COMMENT "Copying shaders to output directory"
)
