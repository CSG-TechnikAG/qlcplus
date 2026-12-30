if(NOT QLC_VULKAN_ENABLED)
    return()
endif()

find_program(QLC_GLSLC glslc HINTS "${Vulkan_GLSLC_EXECUTABLE}")
if(NOT QLC_GLSLC)
    find_program(QLC_GLSLANG_VALIDATOR glslangValidator)
endif()
if(NOT QLC_GLSLC AND NOT QLC_GLSLANG_VALIDATOR)
    message(STATUS "Vulkan Preview3D renderer: disabled (glslc/glslangValidator not found)")
    set(QLC_VULKAN_ENABLED OFF CACHE BOOL "Build the Vulkan Preview3D renderer" FORCE)
    return()
endif()

set(SPIRV_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated_shaders")
file(MAKE_DIRECTORY "${SPIRV_GEN_DIR}")
set(SPIRV_HEADERS "")

# A change of a shared part has to compile every shader again.
file(GLOB SHADER_PARTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.glsl")

# add_p3d_shader(<file> <name> [defines...])
function(add_p3d_shader SRC NAME)
    set(_spv "${SPIRV_GEN_DIR}/${NAME}.spv")
    set(_hdr "${SPIRV_GEN_DIR}/${NAME}.h")
    set(_src "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC}")
    if(QLC_GLSLC)
        add_custom_command(
            OUTPUT "${_spv}" "${_hdr}"
            COMMAND "${QLC_GLSLC}" ${ARGN} --target-env=vulkan1.2 -O -mfmt=c -o "${_spv}" "${_src}"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${_spv} -DOUTPUT=${_hdr} -DNAME=${NAME}
                    -P "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            DEPENDS "${_src}" ${SHADER_PARTS} "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            COMMENT "Compiling Preview3D shader ${NAME}"
            VERBATIM
        )
    else()
        add_custom_command(
            OUTPUT "${_spv}" "${_hdr}"
            COMMAND "${QLC_GLSLANG_VALIDATOR}" ${ARGN} --target-env vulkan1.2 -o "${_spv}" "${_src}"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${_spv} -DOUTPUT=${_hdr} -DNAME=${NAME} -DINPUT_FORMAT=binary
                    -P "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            DEPENDS "${_src}" ${SHADER_PARTS} "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            COMMENT "Compiling Preview3D shader ${NAME} (glslangValidator)"
            VERBATIM
        )
    endif()
    set(SPIRV_HEADERS ${SPIRV_HEADERS} "${_spv}" "${_hdr}" PARENT_SCOPE)
endfunction()

# the surfaces of the scene
add_p3d_shader(preview3d.vert p3d_preview3d_vert)
add_p3d_shader(gbuffer.frag p3d_gbuffer_frag)
add_p3d_shader(preview3d.frag p3d_preview3d_frag)
add_p3d_shader(preview3d.frag p3d_preview3d_rt_frag -DP3D_RAY_QUERY=1)
add_p3d_shader(unlit.vert p3d_unlit_vert)
add_p3d_shader(unlit.frag p3d_unlit_frag)
add_p3d_shader(screen.frag p3d_screen_frag)
# light: once per frame, then for each eye
add_p3d_shader(lightgrid.comp p3d_lightgrid_comp)
add_p3d_shader(lightmap.comp p3d_lightmap_comp)
add_p3d_shader(lightmap.comp p3d_lightmap_rt_comp -DP3D_RAY_QUERY=1)
add_p3d_shader(bounce.comp p3d_bounce_comp)
add_p3d_shader(bounce.comp p3d_bounce_rt_comp -DP3D_RAY_QUERY=1)
add_p3d_shader(probes.comp p3d_probes_comp)
add_p3d_shader(probes.comp p3d_probes_rt_comp -DP3D_RAY_QUERY=1)
add_p3d_shader(rtfx.comp p3d_rtfx_rt_comp -DP3D_RAY_QUERY=1)
add_p3d_shader(rtfx_filter.comp p3d_rtfx_filter_comp)
add_p3d_shader(volume.comp p3d_volume_comp)
add_p3d_shader(volume_filter.comp p3d_volume_filter_comp)
add_p3d_shader(composite.comp p3d_composite_comp)
add_p3d_shader(bloom.comp p3d_bloom_comp)
add_p3d_shader(fullscreen.vert p3d_fullscreen_vert)
add_p3d_shader(tonemap.frag p3d_tonemap_frag)
# panels, hands and controllers in VR
add_p3d_shader(ui_mesh.vert p3d_ui_mesh_vert)
add_p3d_shader(ui_mesh.frag p3d_ui_mesh_frag)
add_p3d_shader(ui_panel.vert p3d_ui_panel_vert)
add_p3d_shader(ui_panel.frag p3d_ui_panel_frag)
add_p3d_shader(ui_hand.vert p3d_ui_hand_vert)
add_p3d_shader(ui_hand.frag p3d_ui_hand_frag)

find_package(Threads REQUIRED)

set(module_name "qlcpluspreview3drender")
add_library(${module_name} STATIC
    vulkanrenderer.cpp vulkanrenderer.h
    scenegeometry.cpp scenegeometry.h
    scenepasses.cpp scenepasses.h
    uipass.cpp uipass.h
    gpudevice.h
    ../preview3duilayer.h
    ${SPIRV_HEADERS}
)
set_target_properties(${module_name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(${module_name} PUBLIC cxx_std_17)
target_include_directories(${module_name} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${QLC_VULKAN_INCLUDE_DIRS}
)
target_include_directories(${module_name} PRIVATE ${SPIRV_GEN_DIR})
target_link_libraries(${module_name} PUBLIC
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Svg
    qlcpluspreview3dcore
    Threads::Threads
    ${QLC_VULKAN_LIBRARY}
)

if(TARGET qlcpluspreview3drender)
    add_executable(preview3d_bench
        bench/main.cpp
    )
    target_compile_features(preview3d_bench PRIVATE cxx_std_17)
    target_include_directories(preview3d_bench PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_CURRENT_SOURCE_DIR}/../core
    )
    target_link_libraries(preview3d_bench PRIVATE
        Qt${QT_MAJOR_VERSION}::Core
        Qt${QT_MAJOR_VERSION}::Gui
        qlcpluspreview3drender
    )
endif()
