# RMKeygen.exe: the vendor's key generator (FR-L5). Never shipped to restaurants.

TEMPLATE = app
TARGET = RMKeygen
QT += widgets

include($$RM_ROOT/common.pri)
include($$RM_ROOT/src/core/use_core.pri)

DESTDIR = $$RM_BUILD/bin
include($$RM_ROOT/qtconf.pri)

HEADERS += keygenwindow.h
SOURCES += main.cpp keygenwindow.cpp
