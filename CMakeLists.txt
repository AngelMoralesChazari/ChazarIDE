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
    resources/resources.qrc
)

target_link_libraries(ChazarIDE PRIVATE Qt6::Widgets)

# Mantiene compatibilidad si se invoca ./build/Axiom o ./build/MiIDE
add_custom_command(TARGET ChazarIDE POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_symlink ChazarIDE $<TARGET_FILE_DIR:ChazarIDE>/Axiom
    COMMAND ${CMAKE_COMMAND} -E create_symlink ChazarIDE $<TARGET_FILE_DIR:ChazarIDE>/MiIDE
)
