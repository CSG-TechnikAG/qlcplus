set(module_name "qlcpluspreview3dcore")

add_library(${module_name} STATIC
    scene/coordinatesystem.cpp scene/coordinatesystem.h
    scene/trussgeometry.cpp scene/trussgeometry.h
    scene/molleton.cpp scene/molleton.h
    scene/preview3dscene.h
    lighting/fixturedescriptor.h
    lighting/fixturelightsolver.cpp lighting/fixturelightsolver.h
    lighting/smokesimulation.cpp lighting/smokesimulation.h
    collision/bvh.cpp collision/bvh.h
    collision/collisionmesh.cpp collision/collisionmesh.h
    collision/collisionbuilders.cpp collision/collisionbuilders.h
    collision/collisionworld.cpp collision/collisionworld.h
    commands/editcontroller.cpp commands/editcontroller.h
    protocol/snapshotcodec.cpp protocol/snapshotcodec.h
    protocol/vrprotocol.cpp protocol/vrprotocol.h
    environment/importedmodel.cpp environment/importedmodel.h
    environment/environmentimporter.cpp environment/environmentimporter.h
    environment/assetstore.cpp environment/assetstore.h
    environment/environmentasset.cpp environment/environmentasset.h
    environment/environmentimportjob.cpp environment/environmentimportjob.h
    third_party/meshoptimizer/simplifier.cpp
    third_party/meshoptimizer/indexgenerator.cpp
    third_party/meshoptimizer/vfetchoptimizer.cpp
    persistence/preview3dschema.cpp persistence/preview3dschema.h
)

set_target_properties(${module_name} PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(${module_name} PUBLIC cxx_std_17)
target_include_directories(${module_name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${module_name} PUBLIC
    Qt${QT_MAJOR_VERSION}::Core
    Qt${QT_MAJOR_VERSION}::Gui
)

# The core is shared with the VR host, so it must stay Widgets- and engine-free.
get_target_property(_qlc_core_link_libs ${module_name} LINK_LIBRARIES)
foreach(_qlc_forbidden Qt${QT_MAJOR_VERSION}::Widgets qlcplusengine qlcplusui)
    if(_qlc_forbidden IN_LIST _qlc_core_link_libs)
        message(FATAL_ERROR "qlcpluspreview3dcore must not link ${_qlc_forbidden}")
    endif()
endforeach()

add_custom_target(preview3dcore_link_check
    COMMAND ${CMAKE_COMMAND}
        -DLINK_TXT=${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${module_name}.dir/link.txt
        -P ${CMAKE_CURRENT_SOURCE_DIR}/../../../test/preview3dcore/check_link_deps.cmake
    DEPENDS ${module_name}
    COMMENT "Checking Preview3D core dependencies"
)
