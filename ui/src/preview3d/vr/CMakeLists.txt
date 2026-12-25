set(module_name "qlcplusvripc")

add_library(${module_name} STATIC
    vrsettings.cpp vrsettings.h
    vriipc.cpp vriipc.h
    vrsupervisor.cpp vrsupervisor.h
    vrpassthrough.cpp vrpassthrough.h
)
set_target_properties(${module_name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(${module_name} PUBLIC cxx_std_17)
target_include_directories(${module_name} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../core
)
target_link_libraries(${module_name} PUBLIC
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Network
    qlcpluspreview3dcore
)
if(QLC_BUILD_VR)
    target_compile_definitions(${module_name} PUBLIC QLC_VR_BUILD_ENABLED=1)
endif()
set_target_properties(${module_name} PROPERTIES AUTOMOC ON)
