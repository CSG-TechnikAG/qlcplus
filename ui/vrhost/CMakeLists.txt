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
endif()
