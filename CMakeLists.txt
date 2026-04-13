cmake_minimum_required(VERSION 3.10)
project(3dRenderer)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build type defaults to Debug
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Compiler warnings
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")

# 1. Find Packages
find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)
find_package(glfw3 REQUIRED)

# 2. Include Directories (Where your .hpp files live)
include_directories(include)

# 3. Collect Source Files
file(GLOB SOURCES "src/*.cpp")

# 4. Create Executable
add_executable(${PROJECT_NAME} ${SOURCES})

# 5. Link Libraries
target_link_libraries(${PROJECT_NAME} 
    OpenGL::GL 
    GLEW::GLEW 
    glfw
)

# 6. Copy Shaders to Build Folder (So the app can find them)
file(COPY shaders DESTINATION ${CMAKE_BINARY_DIR})

# 7. Copy Assets to Build Folder
file(COPY assets DESTINATION ${CMAKE_BINARY_DIR})
