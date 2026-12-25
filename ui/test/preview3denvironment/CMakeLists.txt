set(module_name "preview3denvironment_test")

add_executable(${module_name} WIN32 MACOSX_BUNDLE
    ${module_name}.cpp ${module_name}.h
)

target_compile_features(${module_name} PRIVATE cxx_std_17)
target_link_libraries(${module_name} PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Test
    qlcpluspreview3dcore
)

file(COPY corpus DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

add_executable(preview3denvironment_fuzz fuzz_main.cpp)
target_compile_features(preview3denvironment_fuzz PRIVATE cxx_std_17)
target_link_libraries(preview3denvironment_fuzz PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    qlcpluspreview3dcore
)
