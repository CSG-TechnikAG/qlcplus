# A headset that only exists in memory. The real host code runs against it.
set(fake_runtime "fakexr")
add_library(${fake_runtime} MODULE fakexr.cpp fakexr.h)
target_compile_features(${fake_runtime} PRIVATE cxx_std_17)
target_include_directories(${fake_runtime} PRIVATE ${QLC_OPENXR_INCLUDE_DIR} ${QLC_VULKAN_INCLUDE_DIRS})
target_link_libraries(${fake_runtime} PRIVATE ${QLC_VULKAN_LIBRARY})
if(TARGET OpenXR::headers)
    target_link_libraries(${fake_runtime} PRIVATE OpenXR::headers)
endif()

set(module_name "vrruntime_test")
set(vrhost "${CMAKE_CURRENT_SOURCE_DIR}/../../vrhost")
add_executable(${module_name} ${module_name}.cpp ${module_name}.h
    ${vrhost}/host/hostrenderthread.cpp ${vrhost}/host/hostrenderthread.h
    ${vrhost}/host/hostscene.cpp ${vrhost}/host/hostscene.h
    ${vrhost}/xr/xrsession.cpp ${vrhost}/xr/xrsession.h
)
file(GLOB_RECURSE vr_icons "${vrhost}/ui/icons/*.svg")
qt_add_resources(${module_name} "vrhost_icons" PREFIX "/icons" BASE "${vrhost}/ui/icons" FILES ${vr_icons})
target_compile_features(${module_name} PRIVATE cxx_std_17)
target_include_directories(${module_name} PRIVATE
    ${vrhost} ${vrhost}/host ${vrhost}/xr ${CMAKE_CURRENT_SOURCE_DIR}/../vrinteraction
    ../../src/preview3d/vr ../../src/preview3d/core ../../src/preview3d
    ${QLC_OPENXR_INCLUDE_DIR} ${QLC_VULKAN_INCLUDE_DIRS}
)
target_link_libraries(${module_name} PRIVATE
    Qt${QT_MAJOR_VERSION}::Core Qt${QT_MAJOR_VERSION}::Gui Qt${QT_MAJOR_VERSION}::Test
    qlcplusvripc qlcpluspreview3dcore qlcplusvrhostlib qlcpluspreview3drender
)
target_compile_definitions(${module_name} PRIVATE QLC_PREVIEW3D_VULKAN FAKEXR_LIBRARY="$<TARGET_FILE:${fake_runtime}>")
if(TARGET "${QLC_OPENXR_LOADER_TARGET}")
    target_link_libraries(${module_name} PRIVATE ${QLC_OPENXR_LOADER_TARGET})
else()
    target_link_libraries(${module_name} PRIVATE ${QLC_OPENXR_LOADER_LIBRARY})
endif()
add_dependencies(${module_name} ${fake_runtime})
