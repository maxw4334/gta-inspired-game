# Compiles shaders/*.vert|frag to SPIR-V and embeds them as C++ headers.
find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang
  HINTS $ENV{VULKAN_SDK}/bin ${ANDROID_NDK}/shader-tools/linux-x86_64)
find_program(GLSLC NAMES glslc HINTS $ENV{VULKAN_SDK}/bin ${ANDROID_NDK}/shader-tools/linux-x86_64)
if(NOT GLSLANG_VALIDATOR AND NOT GLSLC)
  message(FATAL_ERROR "Need glslangValidator or glslc (install the Vulkan SDK)")
endif()
set(SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders_gen)
file(MAKE_DIRECTORY ${SHADER_OUT_DIR}/shaders)
file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.vert ${CMAKE_SOURCE_DIR}/shaders/*.frag)
file(GLOB SHADER_INCLUDES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.glsl)
set(SHADER_HEADERS "")
# var: name of the header and of its array; the rest: definitions
function(breakaway_shader src var file)
  set(out ${SHADER_OUT_DIR}/shaders/${file}.h)
  if(GLSLANG_VALIDATOR)
    add_custom_command(OUTPUT ${out}
      COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.3 ${ARGN} -I${CMAKE_SOURCE_DIR}/shaders --vn spv_${var} -o ${out} ${src}
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
  else()
    add_custom_command(OUTPUT ${out}
      COMMAND ${GLSLC} --target-env=vulkan1.3 ${ARGN} -I${CMAKE_SOURCE_DIR}/shaders -mfmt=c -o ${out}.inc ${src}
      COMMAND ${CMAKE_COMMAND} -DIN=${out}.inc -DOUT=${out} -DVAR=spv_${var} -P ${CMAKE_SOURCE_DIR}/cmake/WrapSpv.cmake
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
  endif()
  set(SHADER_HEADERS ${SHADER_HEADERS} ${out} PARENT_SCOPE)
endfunction()
foreach(src ${SHADER_SOURCES})
  get_filename_component(fname ${src} NAME)
  string(REPLACE "." "_" var ${fname})
  if(ANDROID AND fname MATCHES "^rich_") # the desktop's own passes
    continue()
  endif()
  breakaway_shader(${src} ${var} ${fname})
endforeach()
# Desktops: the same shaders once more, also writing motion, normals and reflections (shaders/rich.glsl).
if(NOT ANDROID)
  foreach(fname mesh.vert mesh.frag mesh_solid.frag skin.vert skin.frag skin_solid.frag sky.frag water.frag water_cut.frag trans.frag rain.frag tonemap.frag)
    string(REPLACE "." "_" var ${fname})
    breakaway_shader(${CMAKE_SOURCE_DIR}/shaders/${fname} ${var}_r r_${fname} -DRICH=1)
  endforeach()
  # and where the graphics card can follow rays
  foreach(fname mesh.frag mesh_solid.frag skin.frag skin_solid.frag)
    string(REPLACE "." "_" var ${fname})
    breakaway_shader(${CMAKE_SOURCE_DIR}/shaders/${fname} ${var}_rt rt_${fname} -DRICH=1 -DRAYS=1)
  endforeach()
  breakaway_shader(${CMAKE_SOURCE_DIR}/shaders/rich_ssr.frag rich_ssr_frag_rt rt_rich_ssr.frag -DRAYS=1)
endif()
add_custom_target(breakaway_shaders DEPENDS ${SHADER_HEADERS})
