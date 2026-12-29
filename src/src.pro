TEMPLATE = app
TARGET = EqApoGui

include(src.pri)

DESTDIR = $${BIN_DIR}
OBJECTS_DIR = ../build/$${OUTPUT_DIR}/$${TARGET}
MOC_DIR     = ../build/$${OUTPUT_DIR}/$${TARGET}
RCC_DIR     = ../build/$${OUTPUT_DIR}/$${TARGET}

SOURCES += main.cpp
