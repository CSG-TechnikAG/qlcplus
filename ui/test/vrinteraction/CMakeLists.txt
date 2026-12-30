set(module_name "vrinteraction_test")
add_executable(${module_name} WIN32 MACOSX_BUNDLE
    ${module_name}.cpp ${module_name}.h
    ../../vrhost/host/hostscene.cpp
)
target_compile_features(${module_name} PRIVATE cxx_std_17)
target_include_directories(${module_name} PRIVATE
    ../../vrhost
    ../../vrhost/ui
    ../../vrhost/host
    ../../vrhost/interaction
    ../../src/preview3d/vr
    ../../src/preview3d/core
    ../../src/preview3d
)
target_link_libraries(${module_name} PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Test
    qlcplusvrhostlib
)
# hands and controllers are drawn by the real renderer where there is one
if(TARGET qlcpluspreview3drender)
    target_link_libraries(${module_name} PRIVATE qlcpluspreview3drender)
    target_compile_definitions(${module_name} PRIVATE QLC_PREVIEW3D_VULKAN)
endif()
