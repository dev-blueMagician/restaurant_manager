TARGET = tst_texts
include(../test.pri)
SOURCES += tst_texts.cpp
# The test reads the program's source files to check every text key against the text file.
DEFINES += RM_SOURCE_ROOT=\\\"$$RM_ROOT\\\"
