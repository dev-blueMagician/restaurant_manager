TARGET = tst_screens

# rmapp has to come before rmcore on the link line, so use_app.pri goes first.
include($$RM_ROOT/src/app/use_app.pri)
include(../test.pri)

QT += widgets
INCLUDEPATH += $$RM_ROOT/keygen
HEADERS += $$RM_ROOT/keygen/keygenwindow.h
SOURCES += tst_screens.cpp $$RM_ROOT/keygen/keygenwindow.cpp
