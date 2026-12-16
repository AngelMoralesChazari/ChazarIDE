cmake_minimum_required(VERSION 3.16)
project(ChazarIDE LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(ChazarIDE
    main.cpp
    mainwindow.h
    mainwindow.cpp
    mainwindow.ui
    pythonsyntaxhighlighter.h
    pythonsyntaxhighlighter.cpp
    pythonanalyzer.h
    pythonanalyzer.cpp
    codeeditor.h
    codeeditor.cpp
    terminalwidget.h
    terminalwidget.cpp
    settingsdialog.h
    settingsdialog.cpp
    resources/resources.qrc
)

if(WIN32)
    target_sources(ChazarIDE PRIVATE installer/windows/chazaride.rc)
endif()

target_link_libraries(ChazarIDE PRIVATE Qt6::Widgets)

set_target_properties(ChazarIDE PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.chazaride.app"
    MACOSX_BUNDLE_BUNDLE_NAME "ChazarIDE"
    MACOSX_BUNDLE_BUNDLE_VERSION "0.1.0"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0-beta"
)

# Mantiene compatibilidad en Linux si se invoca ./build/Axiom o ./build/MiIDE
if(UNIX AND NOT APPLE)
    add_custom_command(TARGET ChazarIDE POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E create_symlink ChazarIDE $<TARGET_FILE_DIR:ChazarIDE>/Axiom
        COMMAND ${CMAKE_COMMAND} -E create_symlink ChazarIDE $<TARGET_FILE_DIR:ChazarIDE>/MiIDE
    )
endif()
