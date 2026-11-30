QT += core gui qml quick quickcontrols2 dbus network

CONFIG += c++17 release
TARGET = mortar
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/bidpdf.h \
    src/cli.h \
    src/csi.h \
    src/csv.h \
    src/estimate.h \
    src/filepicker.h \
    src/money.h \
    src/portalfilepicker.h \
    src/takeoff.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bidpdf.cpp \
    src/cli.cpp \
    src/csi.cpp \
    src/csv.cpp \
    src/estimate.cpp \
    src/money.cpp \
    src/portalfilepicker.cpp \
    src/takeoff.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
