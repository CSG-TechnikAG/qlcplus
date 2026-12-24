if(QLC_BUILD_VR)
    add_executable(qlcplus-vr-probe
        probe/main.cpp
    )
    target_compile_features(qlcplus-vr-probe PRIVATE cxx_std_17)
    target_include_directories(qlcplus-vr-probe PRIVATE
        ${QLC_OPENXR_INCLUDE_DIR}
    )
    target_link_libraries(qlcplus-vr-probe PRIVATE
        Qt${QT_MAJOR_VERSION}::Core
    )
    if(TARGET ${QLC_OPENXR_LOADER_TARGET})
        target_link_libraries(qlcplus-vr-probe PRIVATE ${QLC_OPENXR_LOADER_TARGET})
    else()
        target_link_libraries(qlcplus-vr-probe PRIVATE ${QLC_OPENXR_LOADER_LIBRARY})
    endif()
    install(TARGETS qlcplus-vr-probe
        RUNTIME DESTINATION ${INSTALLROOT}/${BINDIR}
        BUNDLE DESTINATION ${INSTALLROOT}/${BINDIR}
    )

    add_executable(qlcplus-vr-host
        main.cpp
        host/vrhostmain.cpp host/vrhostmain.h
    )
    target_compile_features(qlcplus-vr-host PRIVATE cxx_std_17)
    target_include_directories(qlcplus-vr-host PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/host
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/vr
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/core
    )
    target_link_libraries(qlcplus-vr-host PRIVATE
        Qt${QT_MAJOR_VERSION}::Core
        Qt${QT_MAJOR_VERSION}::Gui
        Qt${QT_MAJOR_VERSION}::Network
        qlcplusvripc
        qlcpluspreview3dcore
    )
    install(TARGETS qlcplus-vr-host
        RUNTIME DESTINATION ${INSTALLROOT}/${BINDIR}
        BUNDLE DESTINATION ${INSTALLROOT}/${BINDIR}
    )
endif()
