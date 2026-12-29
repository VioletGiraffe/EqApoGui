# Tests for the app's code, built by scripts/build_tests.bat and run by scripts/run_tests.bat

TEMPLATE = app
TARGET = tests
CONFIG += console

include(../src/src.pri)

QT += testlib # Simulated mouse clicks

Release:OUTPUT_DIR=release/
Debug:OUTPUT_DIR=debug/

DESTDIR = bin/$${OUTPUT_DIR}
OBJECTS_DIR = build/$${OUTPUT_DIR}
MOC_DIR = build/$${OUTPUT_DIR}

INCLUDEPATH += ../src ../cpp-template-utils

DEFINES += FIXTURES_DIR=\\\"$$PWD/fixtures/\\\"

SOURCES += \
	config_tests.cpp \
	main.cpp \
	profile_tests.cpp \
	spectrum_tests.cpp \
	window_tests.cpp

HEADERS += \
	testutils.h
