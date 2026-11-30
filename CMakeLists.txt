cmake_minimum_required(VERSION 3.21)

# Las dependencias viejas (nlohmann-json, discord-rpc, ...) declaran un minimo de CMake < 3.5,
# que CMake 4.x ya no acepta. Esto les permite configurarse igual.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
set(CMAKE_OSX_ARCHITECTURES "x86_64")
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

set(SKIP_BUILDING_CODEGEN off)

project(GDMegaOverlay LANGUAGES CXX VERSION 1.0.0)

file(GLOB SOURCES
  src/*.cpp
  src/*.h
  src/*.c
  src/GUI/*.cpp
  src/GUI/*.h
  src/Hacks/*.cpp
  src/JsonPatches/*.cpp
  src/Macrobot/*.cpp
  src/DiscordRPCManager/*.cpp
)

# Set up the mod binary
add_library(${PROJECT_NAME} SHARED ${SOURCES})

# Geode 6 ya no incluye ghc::filesystem: este shim lo redirige a std::filesystem
# en todos los archivos del mod (requiere src/ghc_compat.hpp)
target_compile_options(${PROJECT_NAME} PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/src/ghc_compat.hpp)

if (NOT DEFINED ENV{GEODE_SDK})
  message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
  message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

target_include_directories(${PROJECT_NAME} PRIVATE src/)

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

set(IMGUI_VERSION "v1.89.2")
CPMAddPackage("gh:matcool/gd-imgui-cocos#geode")




target_link_libraries(${PROJECT_NAME} imgui-cocos)

# Set up dependencies, resources, link Geode
setup_geode_mod(${PROJECT_NAME})


# Get needed modules
include(cmake/git.cmake)

message("Getting modules\n")

# discord-rpc ejecuta clang-format sobre su propio .clang-format (roto con LLVM nuevo).
# Vaciar la variable hace que no lo use.
set(CLANG_FORMAT_CMD "" CACHE FILEPATH "" FORCE)

set(BUILD_PROGRAMS OFF)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)
set(BUILD_EXAMPLES OFF)

include(cmake/nhjson.cmake)
include(cmake/discord-rpc.cmake)
include(cmake/gdr.cmake)
include(cmake/portable-file-dialogs.cmake)
include(cmake/subprocess.cmake)

target_include_directories(${PROJECT_NAME} PRIVATE
  ${nhjson_SOURCE_DIR}/single_include
  ${discord-rpc_SOURCE_DIR}/include
  ${gdr_SOURCE_DIR}/include/gdr
  ${portable-file-dialogs_SOURCE_DIR}
  ${subprocess_SOURCE_DIR}/include
)

target_link_libraries(${PROJECT_NAME} discord-rpc)
