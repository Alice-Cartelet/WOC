QT += core gui widgets network

CONFIG += c++17 release
TARGET = WheatOmicsTool
TEMPLATE = app

INCLUDEPATH += src resources
DEPENDPATH += src resources

HEADERS += \
    src/WheatOmicsTypes.h \
    src/WheatOmicsClient.h \
    src/DataExporter.h \
    src/Widgets.h \
    src/MainWindow.h \
    resources/version.h

SOURCES += \
    src/main.cpp \
    src/WheatOmicsClient.cpp \
    src/DataExporter.cpp \
    src/Widgets.cpp \
    src/MainWindow.cpp

RESOURCES += resources/resources.qrc

win32 {
    RC_FILE = resources/app_icon.rc
}
