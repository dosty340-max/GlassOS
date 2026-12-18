cmake_minimum_required(VERSION 3.31)
project(GlassWriter VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Svg)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(glass-writer
    main.cpp
    document.h document.cpp
)
qt_add_qml_module(glass-writer
    URI Writer
    VERSION 1.0
    QML_FILES qml/Main.qml
    RESOURCES
        icons/bold.svg icons/italic.svg icons/underline.svg icons/strike.svg
        icons/align-left.svg icons/align-center.svg icons/align-right.svg
        icons/bullets.svg icons/numbers.svg icons/link.svg icons/image.svg
        icons/table.svg icons/undo.svg icons/redo.svg icons/search.svg
        icons/more.svg icons/color.svg icons/highlight.svg icons/close.svg icons/minus.svg icons/plus.svg
)
target_link_libraries(glass-writer PRIVATE
    Qt6::Quick Qt6::Svg
)

# .docx support arrives with T-002
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/docxio.cpp)
    find_package(KF6Archive REQUIRED)
    target_sources(glass-writer PRIVATE docxio.h docxio.cpp)
    target_link_libraries(glass-writer PRIVATE KF6::Archive)
    target_compile_definitions(glass-writer PRIVATE HAVE_DOCX=1)
    if(BUILD_TESTING AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/docxio_test.cpp)
        add_executable(docxio_test tests/docxio_test.cpp docxio.cpp)
        target_include_directories(docxio_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_link_libraries(docxio_test PRIVATE Qt6::Gui KF6::Archive)
    endif()
else()
    target_compile_definitions(glass-writer PRIVATE HAVE_DOCX=0)
endif()

include(GNUInstallDirs)
install(TARGETS glass-writer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.glassos.writer.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES org.glassos.writer.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

