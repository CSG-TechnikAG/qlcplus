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
    if(TARGET "${QLC_OPENXR_LOADER_TARGET}")
        target_link_libraries(qlcplus-vr-probe PRIVATE ${QLC_OPENXR_LOADER_TARGET})
    else()
        target_link_libraries(qlcplus-vr-probe PRIVATE ${QLC_OPENXR_LOADER_LIBRARY})
    endif()
    install(TARGETS qlcplus-vr-probe
        RUNTIME DESTINATION ${INSTALLROOT}/${BINDIR}
        BUNDLE DESTINATION ${INSTALLROOT}/${BINDIR}
    )

    add_library(qlcplusvrhostlib STATIC
        ui/vrpanel.cpp ui/vrpanel.h
        ui/vrhostui.cpp ui/vrhostui.h
        ui/vroverlay.cpp ui/vroverlay.h
        ui/quest3_controllermesh.h
        ui/vrsmooth.h
        interaction/vrorigin.cpp interaction/vrorigin.h
        interaction/vrhandinput.cpp interaction/vrhandinput.h
        interaction/vrinteraction.cpp interaction/vrinteraction.h
    )
    set_target_properties(qlcplusvrhostlib PROPERTIES POSITION_INDEPENDENT_CODE ON AUTOMOC ON)
    target_compile_features(qlcplusvrhostlib PUBLIC cxx_std_17)
    target_include_directories(qlcplusvrhostlib PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/vr
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/core
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d
    )
    target_link_libraries(qlcplusvrhostlib PUBLIC
        Qt${QT_MAJOR_VERSION}::Core
        Qt${QT_MAJOR_VERSION}::Gui
        Qt${QT_MAJOR_VERSION}::Svg
        qlcplusvripc
        qlcpluspreview3dcore
    )

    add_executable(qlcplus-vr-host
        main.cpp
        host/vrhostmain.cpp host/vrhostmain.h
        host/hostrenderthread.cpp host/hostrenderthread.h
        host/hostscene.cpp host/hostscene.h
        xr/xrsession.cpp xr/xrsession.h
    )
    qt_add_resources(qlcplus-vr-host "vrhost_icons"
        PREFIX "/icons"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/ui/icons"
        FILES
            ui/icons/lucide/crosshair.svg
            ui/icons/lucide/frame.svg
            ui/icons/lucide/monitor.svg
            ui/icons/lucide/x.svg
            ui/icons/lucide/settings-2.svg
            ui/icons/lucide/pencil-ruler.svg
            ui/icons/lucide/play.svg
            ui/icons/custom/fixtures.svg
            ui/icons/custom/vr-link.svg
            ui/icons/custom/vr-align.svg
            ui/icons/custom/vr-molleton.svg)
    target_compile_features(qlcplus-vr-host PRIVATE cxx_std_17)
    target_include_directories(qlcplus-vr-host PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/host
        ${CMAKE_CURRENT_SOURCE_DIR}/xr
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/vr
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d/core
        ${CMAKE_CURRENT_SOURCE_DIR}/../src/preview3d
        ${QLC_OPENXR_INCLUDE_DIR}
        ${QLC_VULKAN_INCLUDE_DIRS}
    )
    target_link_libraries(qlcplus-vr-host PRIVATE
        Qt${QT_MAJOR_VERSION}::Core
        Qt${QT_MAJOR_VERSION}::Gui
        Qt${QT_MAJOR_VERSION}::Network
        qlcplusvripc
        qlcpluspreview3dcore
        qlcplusvrhostlib
    )
    if(TARGET qlcpluspreview3drender)
        target_link_libraries(qlcplus-vr-host PRIVATE qlcpluspreview3drender)
        target_compile_definitions(qlcplus-vr-host PRIVATE QLC_PREVIEW3D_VULKAN)
    endif()
    if(TARGET "${QLC_OPENXR_LOADER_TARGET}")
        target_link_libraries(qlcplus-vr-host PRIVATE ${QLC_OPENXR_LOADER_TARGET})
    else()
        target_link_libraries(qlcplus-vr-host PRIVATE ${QLC_OPENXR_LOADER_LIBRARY})
    endif()
    install(TARGETS qlcplus-vr-host
        RUNTIME DESTINATION ${INSTALLROOT}/${BINDIR}
        BUNDLE DESTINATION ${INSTALLROOT}/${BINDIR}
    )
endif()
