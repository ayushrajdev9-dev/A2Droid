cmake_minimum_required(VERSION 3.21)

project(A2Droid
    VERSION 0.2.0
    DESCRIPTION "Ultra-lightweight open-source Android runtime and emulator manager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(A2DROID_BUILD_UI "Build Qt 6 desktop application" ON)
option(A2DROID_BUILD_TESTS "Build unit tests" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

add_library(a2droid_warnings INTERFACE)
if(MSVC)
    target_compile_options(a2droid_warnings INTERFACE /W4 /permissive-)
else()
    target_compile_options(a2droid_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wnon-virtual-dtor
        -Woverloaded-virtual
        -Wconversion
        -Wsign-conversion
    )
endif()

set(A2DROID_CORE_SOURCES
    src/core/Logger.cpp
    src/core/Config.cpp
    src/core/DeviceProfile.cpp
    src/security/Sha256.cpp
    src/images/ImageManager.cpp
    src/snapshots/SnapshotManager.cpp
    src/adb/AdbClient.cpp
    src/instances/InstanceOps.cpp
    src/process/ProcessRunner.cpp
    src/process/ManagedProcess.cpp
    src/monitoring/ResourceMonitor.cpp
    src/runtime/QmpClient.cpp
    src/runtime/QemuVmBackend.cpp
    src/runtime/RuntimeManager.cpp
    src/runtime/linux/LinuxContainerBackend.cpp
    src/runtime/linux/LinuxKvmBackend.cpp
    src/runtime/windows/WindowsQemuBackend.cpp
)

if(WIN32)
    list(APPEND A2DROID_CORE_SOURCES src/platform/CapabilityDetector_windows.cpp)
else()
    list(APPEND A2DROID_CORE_SOURCES src/platform/CapabilityDetector_linux.cpp)
endif()

add_library(a2droid_core STATIC ${A2DROID_CORE_SOURCES})
target_include_directories(a2droid_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(a2droid_core PRIVATE a2droid_warnings)
target_compile_definitions(a2droid_core PUBLIC
    A2DROID_VERSION_STR="${PROJECT_VERSION}"
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Threads REQUIRED)
    target_link_libraries(a2droid_core PUBLIC Threads::Threads)
    find_package(ZLIB)
    if(ZLIB_FOUND)
        target_link_libraries(a2droid_core PRIVATE ZLIB::ZLIB)
        target_compile_definitions(a2droid_core PRIVATE A2DROID_HAVE_ZLIB=1)
    endif()
elseif(WIN32)
    target_link_libraries(a2droid_core PRIVATE psapi)
endif()

if(A2DROID_BUILD_UI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network)
    qt_standard_project_setup()

    set(CMAKE_AUTOMOC ON)
    qt_add_executable(a2droid
        ui/main.cpp
        ui/Icons.hpp
        ui/Widgets.hpp
        ui/MainWindow.cpp
        ui/MainWindow.hpp
        ui/Theme.hpp
        src/downloads/DownloadManager.hpp
        src/downloads/DownloadManager.cpp
    )
    target_link_libraries(a2droid PRIVATE
        a2droid_core
        a2droid_warnings
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
    )
    target_include_directories(a2droid PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/ui
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
endif()

if(A2DROID_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
