# Set the minimum required version of CMake.
cmake_minimum_required(VERSION 3.16)

# Define the project name, version, and languages.
# We need C and CXX because you have gl.c and C++ files.
project(RenderingProject LANGUAGES CXX C)

# This generates PathConfig.h in the build directory.
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/PathConfig.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/PathConfig.h"
)

# Set the C++ standard to C++20, as specified in your project file.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Gather all your source files into a variable for clarity.
set(SOURCES
    gl.c
    main.cpp
)

# It's good practice to list headers too, for better IDE integration.
set(HEADERS
    WindowContext.h
    Camera.h
    Shader.h
    hackathlonScene.h
)

# Create the executable from your source and header files.
add_executable(RenderingProject ${SOURCES} ${HEADERS})

# Add the build directory to includes ---
target_include_directories(RenderingProject PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}"
)

# --- Configuration for Dependencies (3dparty) ---

# Add the include directories. CMake uses forward slashes.
# These paths are relative to this CMakeLists.txt file.
target_include_directories(RenderingProject PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/GLEW/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/glad/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/glfw-3.4.bin.WIN64/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/glm"
)

# Add the library directories.
target_link_directories(RenderingProject PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/GLEW/lib/Release/x64"
    "${CMAKE_CURRENT_SOURCE_DIR}/3dparty/glfw-3.4.bin.WIN64/lib-vc2022"
)

# Link the libraries. CMake is smart enough to find the .lib files in the link directories.
target_link_libraries(RenderingProject PRIVATE
    glfw3
)

# Add preprocessor definitions.
target_compile_definitions(RenderingProject PRIVATE _CONSOLE)