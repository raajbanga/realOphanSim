cmake_minimum_required(VERSION 3.24)
project(Ophan LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(MSVC)
  add_compile_options(/W4 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()

find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

# --- core: physics, pure C++, no GPU -------------------------------------
add_library(ophan_core STATIC
  src/core/crystal.cpp
  src/core/optics.cpp
  src/core/orientation.cpp
  src/core/spectrum.cpp
  src/core/tracer.cpp
  src/core/path_class.cpp
  src/core/sky_map.cpp
  src/core/obj_crystal.cpp
)
target_include_directories(ophan_core PUBLIC src)
target_link_libraries(ophan_core PUBLIC Threads::Threads)

# --- io: image writers ----------------------------------------------------
add_library(ophan_io STATIC src/io/image_io.cpp)
target_include_directories(ophan_io PUBLIC src)
target_link_libraries(ophan_io PUBLIC ZLIB::ZLIB)

# --- CPU reference tracer -------------------------------------------------
add_executable(ophan_cpu_reference tools/cpu_reference/main.cpp)
target_link_libraries(ophan_cpu_reference PRIVATE ophan_core ophan_io)

# --- tests ------------------------------------------------------------------
enable_testing()
add_library(ophan_procedural STATIC src/render/procedural.cpp)
target_include_directories(ophan_procedural PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(ophan_procedural PUBLIC Threads::Threads)

add_executable(ophan_tests
  tests/test_main.cpp
  tests/test_optics.cpp
  tests/test_crystal.cpp
  tests/test_orientation.cpp
  tests/test_halos.cpp
  tests/test_procedural.cpp
  tests/test_obj_crystal.cpp
)
target_link_libraries(ophan_tests PRIVATE ophan_core ophan_io ophan_procedural)
target_compile_definitions(ophan_tests PRIVATE OPHAN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME unit COMMAND ophan_tests --fast)
add_test(NAME acceptance_m1 COMMAND ophan_tests --acceptance)
set_tests_properties(acceptance_m1 PROPERTIES TIMEOUT 600)

# --- GPU (M2+) ----------------------------------------------------------------
option(OPHAN_BUILD_GPU "Build Vulkan simulator and viewer" ON)
if(OPHAN_BUILD_GPU)
  if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH /opt/homebrew /usr/local)
  endif()
  find_package(Vulkan REQUIRED)
  find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)

  # Compile every shader to build/shaders/<name>.spv
  file(GLOB OPHAN_SHADER_SOURCES CONFIGURE_DEPENDS
       ${CMAKE_SOURCE_DIR}/shaders/*.comp ${CMAKE_SOURCE_DIR}/shaders/*.vert ${CMAKE_SOURCE_DIR}/shaders/*.frag)
  file(GLOB OPHAN_SHADER_INCLUDES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.glsl)
  set(OPHAN_SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
  set(OPHAN_SPV)
  foreach(src ${OPHAN_SHADER_SOURCES})
    get_filename_component(name ${src} NAME)
    set(out ${OPHAN_SHADER_OUT}/${name}.spv)
    add_custom_command(OUTPUT ${out}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${OPHAN_SHADER_OUT}
      COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.3 -I${CMAKE_SOURCE_DIR}/shaders ${src} -o ${out}
      DEPENDS ${src} ${OPHAN_SHADER_INCLUDES}
      COMMENT "glslang ${name}" VERBATIM)
    list(APPEND OPHAN_SPV ${out})
  endforeach()
  add_custom_target(ophan_shaders ALL DEPENDS ${OPHAN_SPV})

  add_library(ophan_gfx STATIC src/gfx/vk_context.cpp)
  target_include_directories(ophan_gfx PUBLIC src)
  target_link_libraries(ophan_gfx PUBLIC Vulkan::Vulkan)
  target_compile_definitions(ophan_gfx PRIVATE OPHAN_SHADER_DIR_DEFAULT="${OPHAN_SHADER_OUT}")
  add_dependencies(ophan_gfx ophan_shaders)

  add_library(ophan_sim STATIC src/sim/gpu_sim.cpp)
  target_link_libraries(ophan_sim PUBLIC ophan_core ophan_gfx)

  add_executable(ophan_gpu_compare tools/gpu_compare/main.cpp)
  target_link_libraries(ophan_gpu_compare PRIVATE ophan_sim ophan_io)
  add_test(NAME gpu_vs_cpu COMMAND ophan_gpu_compare)
  set_tests_properties(gpu_vs_cpu PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)

  # Viewer (M2/M3): GLFW window, ImGui panel, sky + landscape renderer.
  find_package(glfw3 3.3 QUIET)
  find_path(GLM_INCLUDE_DIR glm/glm.hpp PATHS /opt/homebrew/include)
  if(glfw3_FOUND AND GLM_INCLUDE_DIR)
    include(FetchContent)
    FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.9 GIT_SHALLOW TRUE)
    FetchContent_Declare(cgltf GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git GIT_TAG v1.15 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(imgui cgltf)
    add_library(ophan_imgui STATIC
      ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
      ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
      ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
    target_include_directories(ophan_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(ophan_imgui PUBLIC glfw Vulkan::Vulkan)
    target_compile_options(ophan_imgui PRIVATE -w)

    file(WRITE ${CMAKE_BINARY_DIR}/cgltf_impl.cpp "#define CGLTF_IMPLEMENTATION\n#include <cgltf.h>\n")
    add_library(ophan_cgltf STATIC ${CMAKE_BINARY_DIR}/cgltf_impl.cpp)
    target_include_directories(ophan_cgltf SYSTEM PUBLIC ${cgltf_SOURCE_DIR})

    add_library(ophan_render STATIC src/render/renderer.cpp src/render/snowfield.cpp src/render/textures.cpp)
    target_link_libraries(ophan_render PUBLIC ophan_procedural)
    target_include_directories(ophan_render SYSTEM PUBLIC ${GLM_INCLUDE_DIR})
    target_link_libraries(ophan_render PUBLIC ophan_sim ophan_cgltf)

    add_executable(ophan_viewer src/app/main.cpp)
    target_link_libraries(ophan_viewer PRIVATE ophan_render ophan_imgui ophan_io)
    target_compile_definitions(ophan_viewer PRIVATE OPHAN_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  else()
    message(STATUS "GLFW or GLM not found: viewer disabled")
  endif()
endif()
