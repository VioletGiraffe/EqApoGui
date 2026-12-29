# The app's code except main.cpp, for the app and the tests

QT = core gui widgets
CONFIG += c++latest

# Keep Windows.h from defining min/max macros that break std::min/max in TUs mixing WASAPI and Qt/STL headers
DEFINES += NOMINMAX

msvc*{
	QMAKE_CXXFLAGS += /MP
	QMAKE_CXXFLAGS_WARN_ON = /W4
}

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
	$$PWD/spectrum/SpectrumAnalyzer.cpp \
	$$PWD/spectrum/SpectrumControls.cpp \
	$$PWD/spectrum/SpectrumSource.cpp \
	$$PWD/spectrum/SpectrumWidget.cpp \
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
	$$PWD/spectrum/SpectrumAnalyzer.h \
	$$PWD/spectrum/SpectrumControls.h \
	$$PWD/spectrum/SpectrumSource.h \
	$$PWD/spectrum/SpectrumWidget.h \
	$$PWD/spectrum/WasapiLoopbackCapture.h \
	$$PWD/version.h

LIBS += -lOle32
