QT = core gui widgets

CONFIG += c++latest

# Keep Windows.h from defining min/max macros that break std::min/max in TUs mixing WASAPI and Qt/STL headers
DEFINES += NOMINMAX

msvc*{
	QMAKE_CXXFLAGS += /MP
	QMAKE_CXXFLAGS_WARN_ON = /W4
}

include(3rdparty/3rdparty.pri)

SOURCES += \
	src/ConfigFile.cpp \
	src/EqApoConfig.cpp \
	src/Filter.cpp \
	src/FrequencyResponseWidget.cpp \
	src/MainWindow.cpp \
	src/ProfileEditorWindow.cpp \
	src/ProfileParser.cpp \
	src/main.cpp \
	src/spectrum/SpectrumAnalyzer.cpp \
	src/spectrum/SpectrumWidget.cpp \
	src/spectrum/WasapiLoopbackCapture.cpp


HEADERS += \
	src/ConfigFile.h \
	src/EqApoConfig.h \
	src/Filter.h \
	src/FrequencyResponseWidget.h \
	src/MainWindow.h \
	src/ProfileEditorWindow.h \
	src/ProfileParser.h \
	src/spectrum/SpectrumAnalyzer.h \
	src/spectrum/SpectrumWidget.h \
	src/spectrum/WasapiLoopbackCapture.h \
	src/version.h

LIBS += -lOle32
