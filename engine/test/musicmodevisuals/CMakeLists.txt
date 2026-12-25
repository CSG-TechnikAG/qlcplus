add_executable(musicmodevisuals_test WIN32
    ../common/resource_paths.h
    musicmodevisuals_test.cpp musicmodevisuals_test.h
)
target_include_directories(musicmodevisuals_test PRIVATE
    ../../../plugins/interfaces
    ../../src
    ../../src/musicmode
)

target_link_libraries(musicmodevisuals_test PRIVATE
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
    Qt${QT_MAJOR_VERSION}::Test
    qlcplusengine
)
