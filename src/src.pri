# The app's code except main.cpp, and the libraries it links, for the app and the tests

include(../global.pri)

QT = core gui widgets

Release:OUTPUT_DIR=release
Debug:OUTPUT_DIR=debug

BIN_DIR = $$PWD/../bin/$${OUTPUT_DIR}   # The project files of the submodules put their libraries here

INCLUDEPATH += \
	$$PWD/../code-editor/src \
	$$PWD/../qtutils \
	$$PWD/../cpputils \
	$$PWD/../cpp-template-utils

include(../3rdparty/3rdparty.pri)

SOURCES += \
	$$PWD/ConfigFile.cpp \
	$$PWD/EqApoConfig.cpp \
	$$PWD/Filter.cpp \
	$$PWD/FrequencyResponseWidget.cpp \
	$$PWD/MainWindow.cpp \
	$$PWD/OutputDevice.cpp \
	$$PWD/ProfileEditorWindow.cpp \
	$$PWD/ProfileParser.cpp \
	$$PWD/TextEditorWindow.cpp \
	$$PWD/spectrum/SpectrumAnalyzer.cpp \
	$$PWD/spectrum/SpectrumControls.cpp \
	$$PWD/spectrum/SpectrumSource.cpp \
	$$PWD/spectrum/WasapiLoopbackCapture.cpp

HEADERS += \
	$$PWD/ConfigFile.h \
	$$PWD/EqApoConfig.h \
	$$PWD/Filter.h \
	$$PWD/FrequencyResponseWidget.h \
	$$PWD/MainWindow.h \
	$$PWD/OutputDevice.h \
	$$PWD/ProfileEditorWindow.h \
	$$PWD/ProfileParser.h \
	$$PWD/TextEditorWindow.h \
	$$PWD/spectrum/SpectrumAnalyzer.h \
	$$PWD/spectrum/SpectrumControls.h \
	$$PWD/spectrum/SpectrumSource.h \
	$$PWD/spectrum/WasapiLoopbackCapture.h \
	$$PWD/version.h

LIBS += -L$${BIN_DIR} -lcode_editor -lksyntaxhighlighting -lqtutils -lcpputils -lOle32
