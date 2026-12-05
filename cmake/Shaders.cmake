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
foreach(src ${SHADER_SOURCES})
  get_filename_component(fname ${src} NAME)
  string(REPLACE "." "_" var ${fname})
  set(out ${SHADER_OUT_DIR}/shaders/${fname}.h)
  if(GLSLANG_VALIDATOR)
    add_custom_command(OUTPUT ${out}
      COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.3 -I${CMAKE_SOURCE_DIR}/shaders --vn spv_${var} -o ${out} ${src}
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
  else()
    add_custom_command(OUTPUT ${out}
      COMMAND ${GLSLC} --target-env=vulkan1.3 -I${CMAKE_SOURCE_DIR}/shaders -mfmt=c -o ${out}.inc ${src}
      COMMAND ${CMAKE_COMMAND} -DIN=${out}.inc -DOUT=${out} -DVAR=spv_${var} -P ${CMAKE_SOURCE_DIR}/cmake/WrapSpv.cmake
      DEPENDS ${src} ${SHADER_INCLUDES} VERBATIM)
  endif()
  list(APPEND SHADER_HEADERS ${out})
endforeach()
add_custom_target(breakaway_shaders DEPENDS ${SHADER_HEADERS})
