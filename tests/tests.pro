# Tests for the app's code, built by scripts/build_tests.bat and run by scripts/run_tests.bat

TEMPLATE = app
TARGET = tests
CONFIG += console

include(../src/src.pri)

QT += testlib # Simulated mouse clicks

DESTDIR = bin/$${OUTPUT_DIR}
OBJECTS_DIR = build/$${OUTPUT_DIR}
MOC_DIR = build/$${OUTPUT_DIR}
RCC_DIR = build/$${OUTPUT_DIR}

INCLUDEPATH += ../src ../code-editor/3rdparty/kde/syntax-highlighting/shims

DEFINES += FIXTURES_DIR=\\\"$$PWD/fixtures/\\\"

SOURCES += \
	config_tests.cpp \
	main.cpp \
	profile_tests.cpp \
	spectrum_tests.cpp \
	syntax_tests.cpp \
	window_tests.cpp

HEADERS += \
	testutils.h
