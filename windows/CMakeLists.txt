cmake_minimum_required(VERSION 3.20)
project(Photovisio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Build the media and browser code once for both the application and its tests.
add_library(photovisio-core STATIC
    src/Decoder.cpp src/ParameterStore.cpp src/Pipeline.cpp src/Navigator.cpp src/Settings.cpp
    src/Video.cpp thumbnails/VideoThumbnail.cpp src/Editing.cpp src/Displays.cpp
    src/Network.cpp src/Thumbnails.cpp src/Catalog.cpp src/FileCommands.cpp
    src/ShellActions.cpp src/MediaTools.cpp src/Ui.cpp src/ExifTool.cpp src/ExifDialogs.cpp src/FileTypes.cpp)
target_link_libraries(photovisio-core PUBLIC
    netapi32 mpr windowscodecs ole32 oleaut32 uuid shlwapi user32 shcore
    d2d1 dwrite comdlg32 shell32 gdi32 dwmapi uxtheme comctl32)

# The viewer: a GUI app with no runtime to install.
add_executable(Photovisio WIN32
    src/main.cpp src/Browser.cpp src/Adjustments.cpp
    src/Viewer.cpp src/ViewerEditing.cpp src/ViewerNavigation.cpp src/ViewerGraphics.cpp
    src/AdjustmentsDialog.cpp photovisio.rc)
target_link_libraries(Photovisio PRIVATE photovisio-core d3d11 dxgi dxguid)

# Make the documents referenced by About available in plain CMake builds too.
add_custom_target(photovisio-notices
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:Photovisio>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE" "$<TARGET_FILE_DIR:Photovisio>/LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD-PARTY-NOTICES.md" "$<TARGET_FILE_DIR:Photovisio>/THIRD-PARTY-NOTICES.md"
    VERBATIM)
add_dependencies(Photovisio photovisio-notices)

# Pin the same video engine for direct CMake builds, tests and portable packages.
option(PHOTOVISIO_VIDEO "Stage the verified pv2 runtime (download on first use)" ON)
if(PHOTOVISIO_VIDEO)
    add_custom_target(photovisio-video
        COMMAND "${CMAKE_COMMAND}" "-DOUTPUT_DIR=$<TARGET_FILE_DIR:Photovisio>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/video-pv2.cmake"
        VERBATIM)
    add_dependencies(Photovisio photovisio-video)
endif()

# Console tools: decode timing, and test images for it.
add_executable(photovisio-bench tools/bench.cpp)
target_link_libraries(photovisio-bench PRIVATE photovisio-core)
add_executable(make-test-images tools/make_test_images.cpp)
target_link_libraries(make-test-images PRIVATE windowscodecs ole32 oleaut32 uuid)

add_executable(photovisio-tests tests/photovisio_test.cpp tests/editing_test.cpp tests/dialogs_test.cpp
    tests/video_test.cpp photovisio.rc)
target_link_libraries(photovisio-tests PRIVATE photovisio-core)
if(PHOTOVISIO_VIDEO)
    add_dependencies(photovisio-tests photovisio-video)
endif()
enable_testing()
add_test(NAME photovisio COMMAND photovisio-tests)
add_executable(photovisio-rules ../common/RulesTest.cpp)
add_test(NAME shared-rules COMMAND photovisio-rules)

foreach(target Photovisio photovisio-core photovisio-bench make-test-images photovisio-tests)
    target_include_directories(${target} PRIVATE src)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
    if(MINGW)
        target_compile_options(${target} PRIVATE -O2 -march=x86-64-v2 -Wall -Wno-unknown-pragmas)
        # Static runtime: a single exe, no MinGW DLLs to ship.
        target_link_options(${target} PRIVATE -static -static-libgcc -static-libstdc++)
        if(NOT target STREQUAL photovisio-core)
            target_link_options(${target} PRIVATE -municode)  # wWinMain / wmain
        endif()
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W3 /permissive- /bigobj)
        # Static runtime: no Visual C++ redistributable to install.
        set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endforeach()

if(MSVC)
    # photovisio.rc embeds the per-monitor DPI manifest.
    target_link_options(Photovisio PRIVATE /MANIFEST:NO)
    target_link_options(photovisio-tests PRIVATE /MANIFEST:NO)
endif()
