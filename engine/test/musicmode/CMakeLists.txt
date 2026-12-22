add_executable(musicmode_test WIN32
    ../common/resource_paths.h
    musicmode_test.cpp musicmode_test.h
)
target_include_directories(musicmode_test PRIVATE
    ../../../plugins/interfaces
    ../../src
    ../../src/musicmode
)

target_link_libraries(musicmode_test PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Test
    qlcplusengine
)
