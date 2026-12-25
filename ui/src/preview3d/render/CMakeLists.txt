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

function(add_p3d_shader SRC STAGE NAME EXTRA_FLAGS)
    set(_spv "${SPIRV_GEN_DIR}/${NAME}.${STAGE}")
    set(_hdr "${SPIRV_GEN_DIR}/${NAME}.h")
    if(QLC_GLSLC)
        add_custom_command(
            OUTPUT "${_spv}" "${_hdr}"
            COMMAND "${QLC_GLSLC}" ${EXTRA_FLAGS} -mfmt=c -o "${_spv}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC}"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${_spv} -DOUTPUT=${_hdr} -DNAME=${NAME}
                    -P "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC}" "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            COMMENT "Compiling Preview3D shader ${NAME}"
            VERBATIM
        )
    else()
        string(REPLACE "--target-env=" "--target-env " _vflags "${EXTRA_FLAGS}")
        separate_arguments(_vflags UNIX_COMMAND "${_vflags}")
        add_custom_command(
            OUTPUT "${_spv}" "${_hdr}"
            COMMAND "${QLC_GLSLANG_VALIDATOR}" ${_vflags} -o "${_spv}" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC}"
            COMMAND "${CMAKE_COMMAND}" -DINPUT=${_spv} -DOUTPUT=${_hdr} -DNAME=${NAME} -DINPUT_FORMAT=binary
                    -P "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SRC}" "${CMAKE_SOURCE_DIR}/cmake/spirv_header.cmake"
            COMMENT "Compiling Preview3D shader ${NAME} (glslangValidator)"
            VERBATIM
        )
    endif()
    set(SPIRV_HEADERS ${SPIRV_HEADERS} "${_spv}" "${_hdr}" PARENT_SCOPE)
endfunction()

add_p3d_shader(preview3d.vert vert p3d_preview3d_vert "--target-env=vulkan1.2")
add_p3d_shader(preview3d.frag frag p3d_preview3d_frag "--target-env=vulkan1.2")
add_p3d_shader(preview3d.frag frag p3d_preview3d_rt_frag "-DP3D_RAY_QUERY=1 --target-env=vulkan1.2")
add_p3d_shader(unlit.vert vert p3d_unlit_vert "--target-env=vulkan1.2")
add_p3d_shader(unlit.frag frag p3d_unlit_frag "--target-env=vulkan1.2")
add_p3d_shader(screen.frag frag p3d_screen_frag "--target-env=vulkan1.2")
add_p3d_shader(fullscreen.vert vert p3d_fullscreen_vert "--target-env=vulkan1.2")
add_p3d_shader(tonemap.frag frag p3d_tonemap_frag "--target-env=vulkan1.2")
add_p3d_shader(volumetric.frag frag p3d_volumetric_frag "--target-env=vulkan1.2")

set(module_name "qlcpluspreview3drender")
add_library(${module_name} STATIC
    vulkanrenderer.cpp vulkanrenderer.h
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
    qlcpluspreview3dcore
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
