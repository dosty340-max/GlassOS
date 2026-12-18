cmake_minimum_required(VERSION 3.31)
project(GlassEditor VERSION 1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(glass-editor main.cpp document.h document.cpp highlighter.h highlighter.cpp)
qt_add_qml_module(glass-editor URI Editor VERSION 1.0 QML_FILES qml/Main.qml qml/TextPage.qml
    RESOURCES icons/close.svg icons/search.svg icons/undo.svg icons/redo.svg icons/plus.svg icons/minus.svg)
target_link_libraries(glass-editor PRIVATE Qt6::Quick)

if(BUILD_TESTING)
    add_executable(editor_test tests/editor_test.cpp document.h document.cpp highlighter.h highlighter.cpp)
    target_include_directories(editor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(editor_test PRIVATE Qt6::Quick)
endif()

include(GNUInstallDirs)
install(TARGETS glass-editor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.glassos.editor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES org.glassos.editor.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
