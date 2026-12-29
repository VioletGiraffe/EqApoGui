# Compiler settings for the app, the tests and the libraries: the project files of the submodules include this file too
# Every warning option goes in QMAKE_CXXFLAGS_WARN_ON: CONFIG += warn_off drops that variable

CONFIG -= c++17
CONFIG -= c++2a
CONFIG += strict_c++ c++2b

Release:DEFINES += NDEBUG=1
Debug:DEFINES += _DEBUG

DEFINES += WIN32_LEAN_AND_MEAN NOMINMAX
QMAKE_CXXFLAGS += /MP /Zi /FS /utf-8
QMAKE_CXXFLAGS += /std:c++latest /permissive- /Zc:__cplusplus
QMAKE_CXXFLAGS_WARN_ON = /W4 /wd4251
QMAKE_CXXFLAGS_WARN_ON += /we4715 /we4716 # not all control paths return a value / must return a value
QMAKE_CXXFLAGS_WARN_ON += /we4172         # returning address of local variable or temporary
QMAKE_CXXFLAGS_WARN_ON += /we4700         # uninitialized local variable used
QMAKE_CXXFLAGS_WARN_ON += /we4477         # printf format string does not match the argument
QMAKE_CXXFLAGS_WARN_ON += /we4551         # function call missing argument list
QMAKE_CXXFLAGS_WARN_ON += /we4552 /we4553 # operator has no effect; did you intend '='?
QMAKE_LFLAGS += /DEBUG

Debug:QMAKE_CXXFLAGS += /JMC

Release:QMAKE_CXXFLAGS += /GL
Release:QMAKE_LFLAGS += /OPT:REF /OPT:ICF /LTCG:INCREMENTAL
