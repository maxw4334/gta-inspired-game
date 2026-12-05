cmake_minimum_required(VERSION 3.22)
project(Breakaway LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(cmake/Deps.cmake)
include(cmake/Shaders.cmake)

file(GLOB_RECURSE BREAKAWAY_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)

if(ANDROID)
  add_library(main SHARED ${BREAKAWAY_SOURCES})
  set(GAME_TARGET main)
else()
  add_executable(breakaway WIN32 ${BREAKAWAY_SOURCES})
  set(GAME_TARGET breakaway)
endif()

add_dependencies(${GAME_TARGET} breakaway_shaders)
target_include_directories(${GAME_TARGET} PRIVATE src ${SHADER_OUT_DIR} ${BREAKAWAY_THIRDPARTY_INCLUDES})
target_compile_definitions(${GAME_TARGET} PRIVATE VK_NO_PROTOTYPES GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_FORCE_RADIANS GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(${GAME_TARGET} PRIVATE SDL3::SDL3-static Jolt breakaway_thirdparty)

if(WIN32)
  if(MINGW)
    target_link_options(${GAME_TARGET} PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
  target_compile_definitions(${GAME_TARGET} PRIVATE VK_USE_PLATFORM_WIN32_KHR)
elseif(ANDROID)
  target_link_libraries(${GAME_TARGET} PRIVATE android log)
  target_compile_definitions(${GAME_TARGET} PRIVATE VK_USE_PLATFORM_ANDROID_KHR)
  target_link_options(${GAME_TARGET} PRIVATE "-Wl,-z,max-page-size=16384")
else()
  target_link_libraries(${GAME_TARGET} PRIVATE dl pthread)
endif()

if(NOT ANDROID)
  add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/data $<TARGET_FILE_DIR:${GAME_TARGET}>/data)
endif()
