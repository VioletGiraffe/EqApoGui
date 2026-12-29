TEMPLATE = app
TARGET = EqApoGui

include(src.pri)

DESTDIR = $${BIN_DIR}
OBJECTS_DIR = ../build/$${OUTPUT_DIR}/$${TARGET}
MOC_DIR     = ../build/$${OUTPUT_DIR}/$${TARGET}
RCC_DIR     = ../build/$${OUTPUT_DIR}/$${TARGET}

SOURCES += main.cpp

# The exe's icon and version info. Qt also shows the icon on every window that has no icon of its own.
RC_ICONS = res/app-icon.ico
VERSION_LINE = $$cat($$PWD/version.h, lines)
VERSION_LINE = $$find(VERSION_LINE, VersionString)
VERSION = $$replace(VERSION_LINE, "[^0-9.]", "")
isEmpty(VERSION): error("No VersionString in version.h")
QMAKE_TARGET_COMPANY = VioletGiraffe
QMAKE_TARGET_PRODUCT = EqApoGui
QMAKE_TARGET_DESCRIPTION = Equalizer APO Profile Selector
QMAKE_TARGET_COPYRIGHT = Copyright 2025 VioletGiraffe
