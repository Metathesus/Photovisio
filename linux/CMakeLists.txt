cmake_minimum_required(VERSION 3.20)
project(PhotovisioLinux VERSION 0.8.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS PrintSupport Widgets Concurrent OpenGLWidgets)
# The full repository also carries the client headers used by Windows.
find_path(MPV_INCLUDE_DIR mpv/render_gl.h
    HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../build/mpv-dev/usr/include"
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/../Sources/CMpv/include" REQUIRED)
qt_add_executable(photovisio main.cpp)
target_compile_definitions(photovisio PRIVATE PHOTOVISIO_VERSION_TEXT="${PROJECT_VERSION}")
target_link_libraries(photovisio PRIVATE Qt6::PrintSupport Qt6::Widgets Qt6::Concurrent Qt6::OpenGLWidgets)
target_include_directories(photovisio PRIVATE ${MPV_INCLUDE_DIR})
qt_add_resources(photovisio branding PREFIX "/" BASE "../docs/branding" FILES "../docs/branding/photovisio.png")
install(TARGETS photovisio RUNTIME DESTINATION bin)
install(FILES photovisio.desktop DESTINATION share/applications)
install(FILES ../docs/branding/photovisio.png DESTINATION share/icons/hicolor/512x512/apps)
install(FILES ../LICENSE ../AUTHORS.md ../THIRD-PARTY-NOTICES.md README.md DESTINATION share/doc/photovisio)


install(FILES smb.py DESTINATION lib/photovisio)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(photovisio-rules ../common/RulesTest.cpp)
    add_test(NAME shared-rules COMMAND photovisio-rules)
    add_executable(catalog-tests test_catalog.cpp)
    target_link_libraries(catalog-tests PRIVATE Qt6::Widgets Qt6::Concurrent)
    add_test(NAME catalog COMMAND catalog-tests -platform offscreen)
    add_test(NAME smb COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test_smb.py")
    set_tests_properties(catalog smb PROPERTIES TIMEOUT 20)
endif()
