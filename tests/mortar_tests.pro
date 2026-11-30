QT += core gui qml quick quickcontrols2 testlib dbus network
CONFIG += c++17 testcase
TARGET = mortar_tests
TEMPLATE = app

INCLUDEPATH += ../src
DEFINES += MORTAR_SOURCE_DIR=\\\"$$absolute_path($$PWD/..)\\\"

HEADERS += fakepicker.h ../src/backend.h ../src/filepicker.h ../src/theme.h ../src/translator.h
SOURCES += main.cpp mortar_tests.cpp window_tests.cpp ../src/backend.cpp ../src/bidpdf.cpp ../src/cli.cpp \
    ../src/csi.cpp ../src/csv.cpp ../src/estimate.cpp ../src/money.cpp ../src/takeoff.cpp ../src/theme.cpp \
    ../src/translator.cpp
RESOURCES += ../src/resources.qrc
