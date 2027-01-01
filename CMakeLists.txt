cmake_minimum_required(VERSION 3.22)
project(Breakaway LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)

# OpenAL Soft 1.25.2, built beforehand from its own source (third_party/openal-soft/README.md). A shared library on purpose: it is
# opened while the game runs, so that anybody may put another one in its place (LGPL 2.1).
set(OPENAL_DIR ${CMAKE_SOURCE_DIR}/third_party/openal-soft)
if(WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
  set(OPENAL_FILE ${OPENAL_DIR}/windows-arm64/OpenAL32.dll)
elseif(WIN32)
  set(OPENAL_FILE ${OPENAL_DIR}/windows-x64/OpenAL32.dll)
else()
  set(OPENAL_FILE ${OPENAL_DIR}/linux-x64/libopenal.so.1)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(cmake/Deps.cmake)
include(cmake/Shaders.cmake)

file(GLOB_RECURSE BREAKAWAY_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
file(GLOB EDITOR_SOURCES CONFIGURE_DEPENDS src/editor/*.cpp src/editor/*.h)
if(EDITOR_SOURCES)
  list(REMOVE_ITEM BREAKAWAY_SOURCES ${EDITOR_SOURCES}) # the World Builder: a program of its own, further down
endif()

if(ANDROID)
  add_library(main SHARED ${BREAKAWAY_SOURCES})
  set(GAME_TARGET main)
else()
  # everything but main.cpp goes into the game and into the World Builder
  list(REMOVE_ITEM BREAKAWAY_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)
  add_library(breakaway_core OBJECT ${BREAKAWAY_SOURCES})
  add_executable(breakaway WIN32 src/main.cpp $<TARGET_OBJECTS:breakaway_core>)
  set(GAME_TARGET breakaway)
endif()

function(breakaway_setup GAME_TARGET)
  add_dependencies(${GAME_TARGET} breakaway_shaders)
  target_include_directories(${GAME_TARGET} PRIVATE ${CMAKE_SOURCE_DIR}/src ${OPENAL_DIR}/include ${SHADER_OUT_DIR} ${BREAKAWAY_THIRDPARTY_INCLUDES})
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
endfunction()
breakaway_setup(${GAME_TARGET})

if(NOT ANDROID)
  breakaway_setup(breakaway_core)
  add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/data $<TARGET_FILE_DIR:${GAME_TARGET}>/data
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OPENAL_FILE} $<TARGET_FILE_DIR:${GAME_TARGET}>)

  # The World Builder: Dear ImGui with docking, and ImGuizmo
  breakaway_dep(imgui https://github.com/ocornut/imgui.git v1.92.9-docking)
  breakaway_dep(ImGuizmo https://github.com/CedricGuillemet/ImGuizmo.git 5b473bc30438dc128520b90b688745bca85c4a91)
  add_library(breakaway_imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp ${ImGuizmo_SOURCE_DIR}/src/ImGuizmo.cpp)
  target_include_directories(breakaway_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp ${ImGuizmo_SOURCE_DIR}/src)
  target_compile_definitions(breakaway_imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES VK_NO_PROTOTYPES)
  target_link_libraries(breakaway_imgui PUBLIC SDL3::SDL3-static breakaway_thirdparty)
  add_executable(breakaway_editor WIN32 ${EDITOR_SOURCES} $<TARGET_OBJECTS:breakaway_core>)
  breakaway_setup(breakaway_editor)
  target_link_libraries(breakaway_editor PRIVATE breakaway_imgui)
  add_dependencies(breakaway_editor ${GAME_TARGET})
endif()
