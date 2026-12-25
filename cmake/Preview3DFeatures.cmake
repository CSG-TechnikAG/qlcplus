# Feature gates for the Preview3D core, Vulkan renderer, and VR mode.
# Included from the top-level CMakeLists.txt after variables.cmake.

include(FetchContent)
# CMake before 3.24 (Ubuntu 22.04) does not know this option.
set(QLC_FETCH_OPTIONS "")
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
    set(QLC_FETCH_OPTIONS DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()

option(QLC_BUILD_PREVIEW3D_CORE "Build the headless Preview3D core" ON)
option(QLC_BUILD_VULKAN "Build the Vulkan Preview3D renderer (Qt 6, Windows/Linux)" ON)
option(QLC_BUILD_VR "Build VR mode (Qt 6, Windows/Linux, requires Vulkan)" ON)

# The core only needs QtCore/QtGui and C++17, so Qt 5 builds use it too; that
# keeps the truss geometry and persistence adapters single-sourced.
set(QLC_BUILD_PREVIEW3D_CORE ON CACHE BOOL "Build the headless Preview3D core" FORCE)
set(QLC_PREVIEW3D_CORE_ENABLED ON)

set(QLC_VULKAN_ENABLED OFF)
set(QLC_VULKAN_INCLUDE_DIRS "")
set(QLC_VULKAN_LIBRARY "")
set(QLC_VULKAN_FOUND FALSE)

if(QLC_BUILD_VULKAN)
    if(QT_VERSION_MAJOR LESS 6 OR APPLE)
        message(STATUS "Vulkan Preview3D renderer: ignored on this Qt/platform target")
        set(QLC_BUILD_VULKAN OFF CACHE BOOL "Build the Vulkan Preview3D renderer" FORCE)
    else()
        find_package(Vulkan QUIET)
        if(Vulkan_FOUND)
            set(QLC_VULKAN_INCLUDE_DIRS ${Vulkan_INCLUDE_DIRS})
            set(QLC_VULKAN_LIBRARY ${Vulkan_LIBRARIES})
            set(QLC_VULKAN_FOUND TRUE)
        else()
            find_path(QLC_VULKAN_INCLUDE_DIR vulkan/vulkan.h)
            find_library(QLC_VULKAN_LIBRARY_LOCAL NAMES vulkan vulkan-1)
            if(NOT QLC_VULKAN_INCLUDE_DIR)
                FetchContent_Declare(VulkanHeaders
                    URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.3.296.tar.gz
                    URL_HASH SHA256=e204e0b3c19f622d197df945737f5db913d6621830999b8578d34e80a7c90585
                    ${QLC_FETCH_OPTIONS})
                # Headers only: do not add the upstream CMake project.
                FetchContent_GetProperties(VulkanHeaders)
                if(NOT vulkanheaders_POPULATED)
                    FetchContent_Populate(VulkanHeaders)
                endif()
                set(QLC_VULKAN_INCLUDE_DIR ${vulkanheaders_SOURCE_DIR}/include)
            endif()
            if(QLC_VULKAN_INCLUDE_DIR AND QLC_VULKAN_LIBRARY_LOCAL)
                set(QLC_VULKAN_INCLUDE_DIRS ${QLC_VULKAN_INCLUDE_DIR})
                set(QLC_VULKAN_LIBRARY ${QLC_VULKAN_LIBRARY_LOCAL})
                set(QLC_VULKAN_FOUND TRUE)
            endif()
        endif()
        if(QLC_VULKAN_FOUND)
            set(QLC_VULKAN_ENABLED ON)
            message(STATUS "Vulkan Preview3D renderer: enabled")
        else()
            message(STATUS "Vulkan Preview3D renderer: disabled (Vulkan headers/loader not found)")
            set(QLC_BUILD_VULKAN OFF CACHE BOOL "Build the Vulkan Preview3D renderer" FORCE)
        endif()
    endif()
endif()

set(QLC_OPENXR_ENABLED OFF)
set(QLC_OPENXR_INCLUDE_DIR "")
set(QLC_OPENXR_LOADER_LIBRARY "")

if(QLC_BUILD_VR)
    if(NOT QLC_VULKAN_ENABLED)
        message(STATUS "VR mode: disabled (requires the Vulkan renderer)")
        set(QLC_BUILD_VR OFF CACHE BOOL "Build VR mode" FORCE)
    else()
        # names of their own: a variable that is set already is not searched for
        find_path(QLC_OPENXR_INCLUDE_LOCAL openxr/openxr.h)
        if(QLC_OPENXR_INCLUDE_LOCAL)
            # The VR host needs newer headers than e.g. Ubuntu 22.04 has.
            file(STRINGS "${QLC_OPENXR_INCLUDE_LOCAL}/openxr/openxr.h" _qlc_openxr_new
                REGEX "define XR_KHR_GENERIC_CONTROLLER_EXTENSION_NAME")
            if(_qlc_openxr_new)
                set(QLC_OPENXR_INCLUDE_DIR ${QLC_OPENXR_INCLUDE_LOCAL})
            else()
                message(STATUS "VR mode: the installed OpenXR SDK is too old, using a newer one")
            endif()
        endif()
        find_library(QLC_OPENXR_LOADER_LIBRARY_LOCAL NAMES openxr_loader)
        if(QLC_OPENXR_LOADER_LIBRARY_LOCAL)
            set(QLC_OPENXR_LOADER_LIBRARY ${QLC_OPENXR_LOADER_LIBRARY_LOCAL})
        endif()
        if(NOT QLC_OPENXR_INCLUDE_DIR OR NOT QLC_OPENXR_LOADER_LIBRARY)
            set(BUILD_LOADER ON CACHE BOOL "" FORCE)
            set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
            set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
            set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
            set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)
            # The SDK has the loader and the headers only: no Python, X11 or OpenGL needed.
            FetchContent_Declare(OpenXRSource
                URL https://github.com/KhronosGroup/OpenXR-SDK/archive/refs/tags/release-1.1.60.tar.gz
                URL_HASH SHA256=a55afd26df6cb41ea8217e8375e3d4ffabdef047141f22ffe725d1c3adb1c43b
                ${QLC_FETCH_OPTIONS})
            FetchContent_MakeAvailable(OpenXRSource)
            set(QLC_OPENXR_INCLUDE_DIR ${openxrsource_SOURCE_DIR}/include)
            set(QLC_OPENXR_LOADER_LIBRARY openxr_loader)
            set(QLC_OPENXR_LOADER_TARGET openxr_loader)
            # The loader treats -Wundef as an error, and the headers of some
            # MinGW versions do not know WINAPI_PARTITION_SYSTEM.
            if(MINGW)
                target_compile_options(openxr_loader PRIVATE -Wno-undef)
            endif()
        endif()
        if(QLC_OPENXR_INCLUDE_DIR AND QLC_OPENXR_LOADER_LIBRARY)
            set(QLC_OPENXR_ENABLED ON)
            message(STATUS "VR mode: enabled (OpenXR)")
        else()
            message(STATUS "VR mode: disabled (OpenXR SDK/loader not found)")
            set(QLC_BUILD_VR OFF CACHE BOOL "Build VR mode" FORCE)
        endif()
    endif()
endif()
