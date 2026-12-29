QT += core gui qml quick quickcontrols2 dbus

CONFIG += c++17 release
TARGET = display-setup
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/cli.h \
    src/hypr_client.h \
    src/monitors_model.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/hypr_client.cpp \
    src/monitors_model.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
