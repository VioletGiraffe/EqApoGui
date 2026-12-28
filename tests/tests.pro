# Tests for the app's code, built by scripts/build_tests.bat and run by scripts/run_tests.bat

TEMPLATE = app
TARGET = tests
CONFIG += console c++latest
QT = core

DEFINES += NOMINMAX

msvc*{
	QMAKE_CXXFLAGS += /MP
	QMAKE_CXXFLAGS_WARN_ON = /W4
}

Release:OUTPUT_DIR=release/
Debug:OUTPUT_DIR=debug/

DESTDIR = bin/$${OUTPUT_DIR}
OBJECTS_DIR = build/$${OUTPUT_DIR}
MOC_DIR = build/$${OUTPUT_DIR}

INCLUDEPATH += ../src ../cpp-template-utils

DEFINES += FIXTURES_DIR=\\\"$$PWD/fixtures/\\\"

SOURCES += \
	../src/ConfigFile.cpp \
	../src/EqApoConfig.cpp \
	../src/Filter.cpp \
	../src/ProfileParser.cpp \
	config_tests.cpp \
	main.cpp \
	profile_tests.cpp

HEADERS += \
	../src/ConfigFile.h \
	../src/EqApoConfig.h \
	../src/Filter.h \
	../src/ProfileParser.h \
	testutils.h
