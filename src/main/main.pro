# RestaurantManager.exe

TEMPLATE = app
TARGET = RestaurantManager
QT += widgets sql printsupport

include($$RM_ROOT/common.pri)
include($$RM_ROOT/src/app/use_app.pri)
include($$RM_ROOT/src/core/use_core.pri)

DESTDIR = $$RM_BUILD/bin
include($$RM_ROOT/qtconf.pri)

SOURCES += main.cpp

# The logo, for Explorer, the taskbar and shortcuts (drawn from resources/icons/logo.svg).
RC_ICONS = $$RM_ROOT/resources/icons/app.ico
