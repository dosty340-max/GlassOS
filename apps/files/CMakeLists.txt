cmake_minimum_required(VERSION 3.31)
project(GlassFiles VERSION 1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Concurrent)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(glass-files main.cpp filemodel.h filemodel.cpp fileoperations.h fileoperations.cpp)
qt_add_qml_module(glass-files URI Files VERSION 1.0 QML_FILES qml/Main.qml
    RESOURCES icons/archive.svg icons/back.svg icons/big-file.svg icons/big-folder.svg icons/code.svg icons/desktop.svg icons/documents.svg icons/downloads.svg icons/drive.svg icons/file.svg icons/folder.svg icons/forward.svg icons/grid.svg icons/home.svg icons/image.svg icons/list.svg icons/more.svg icons/music.svg icons/new-folder.svg icons/paste.svg icons/pictures.svg icons/plus.svg icons/search.svg icons/sheet.svg icons/text.svg icons/trash.svg icons/up.svg icons/videos.svg)
target_link_libraries(glass-files PRIVATE Qt6::Quick Qt6::Concurrent)

if(BUILD_TESTING)
    add_executable(files_test tests/files_test.cpp filemodel.h filemodel.cpp fileoperations.h fileoperations.cpp)
    target_include_directories(files_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    find_package(Qt6 REQUIRED COMPONENTS Test)
    target_link_libraries(files_test PRIVATE Qt6::Gui Qt6::Concurrent Qt6::Test)
endif()

include(GNUInstallDirs)
install(TARGETS glass-files RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.glassos.files.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES org.glassos.files.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
