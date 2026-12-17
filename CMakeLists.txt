cmake_minimum_required(VERSION 3.16)

project(WheatOmicsTool VERSION 1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

set(PROJECT_SOURCES
    src/main.cpp
    src/WheatOmicsTypes.h
    src/WheatOmicsClient.h
    src/WheatOmicsClient.cpp
    src/DataExporter.h
    src/DataExporter.cpp
    src/Widgets.h
    src/Widgets.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    resources/version.h
    resources/resources.qrc
)

if(WIN32)
    list(APPEND PROJECT_SOURCES resources/app_icon.rc)
endif()

qt_add_executable(WheatOmicsTool
    WIN32
    ${PROJECT_SOURCES}
)

target_include_directories(WheatOmicsTool PRIVATE src resources)

target_link_libraries(WheatOmicsTool PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
