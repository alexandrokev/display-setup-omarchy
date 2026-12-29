QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = display-setup_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/cli.h \
    ../src/hypr_client.h \
    ../src/monitors_model.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    display-setup_tests.cpp \
    ../src/backend.cpp \
    ../src/cli.cpp \
    ../src/hypr_client.cpp \
    ../src/monitors_model.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
