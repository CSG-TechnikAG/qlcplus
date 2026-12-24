add_executable(fakehost fakehost_main.cpp)
target_compile_features(fakehost PRIVATE cxx_std_17)
target_include_directories(fakehost PRIVATE
    ../../src/preview3d/vr
    ../../src/preview3d/core
)
target_link_libraries(fakehost PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Network
    qlcplusvripc
)

set(module_name "vrlifecycle_test")
add_executable(${module_name} ${module_name}.cpp ${module_name}.h)
target_compile_features(${module_name} PRIVATE cxx_std_17)
target_include_directories(${module_name} PRIVATE
    ../../src/preview3d/vr
    ../../src/preview3d/core
)
target_link_libraries(${module_name} PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Test
    qlcplusvripc
)
add_dependencies(${module_name} fakehost)
if(TARGET qlcplus-vr-host)
    target_compile_definitions(${module_name} PRIVATE
        QLC_VR_TEST_HOST_PATH="$<TARGET_FILE:qlcplus-vr-host>")
    add_dependencies(${module_name} qlcplus-vr-host)
endif()
