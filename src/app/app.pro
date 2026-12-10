# rmapp: the screens and dialogs (section 13). No SQL and no business rules here: those are in rmcore.
# It is a static library so the screen tests can open every screen (NFR-9). src/main builds the program.

TEMPLATE = lib
TARGET = rmapp
CONFIG += staticlib
QT += widgets sql printsupport svg

include($$RM_ROOT/common.pri)

DESTDIR = $$RM_BUILD/lib
INCLUDEPATH += $$PWD $$RM_ROOT/src/core

HEADERS += \
    theme.h \
    inputhelper.h \
    userstab.h \
    uihelpers.h \
    currencyui.h \
    application.h \
    activationdialog.h \
    firstrundialog.h \
    signindialog.h \
    resetpassworddialog.h \
    accountdialogs.h \
    lockscreen.h \
    mainwindow.h \
    homepage.h \
    chartview.h \
    reportspage.h \
    tierstab.h \
    backuptab.h \
    settingspage.h \
    currenciestab.h \
    liststab.h \
    stockpage.h \
    ingredientstab.h \
    stockentrytab.h \
    countstab.h \
    movementstab.h \
    pickers.h \
    supplierspage.h \
    receiptsui.h \
    ordersui.h \
    returnsui.h \
    purchasingpage.h \
    recipeeditor.h \
    recipespage.h \
    salespage.h \
    billstab.h \
    customerspage.h \
    roomstab.h \
    reportview.h \
    rateinput.h \
    financepage.h \
    startup.h

SOURCES += \
    theme.cpp \
    inputhelper.cpp \
    userstab.cpp \
    uihelpers.cpp \
    currencyui.cpp \
    application.cpp \
    activationdialog.cpp \
    firstrundialog.cpp \
    signindialog.cpp \
    resetpassworddialog.cpp \
    accountdialogs.cpp \
    lockscreen.cpp \
    mainwindow.cpp \
    homepage.cpp \
    chartview.cpp \
    reportspage.cpp \
    tierstab.cpp \
    backuptab.cpp \
    settingspage.cpp \
    currenciestab.cpp \
    liststab.cpp \
    stockpage.cpp \
    ingredientstab.cpp \
    stockentrytab.cpp \
    countstab.cpp \
    movementstab.cpp \
    pickers.cpp \
    supplierspage.cpp \
    receiptsui.cpp \
    ordersui.cpp \
    returnsui.cpp \
    purchasingpage.cpp \
    recipeeditor.cpp \
    recipespage.cpp \
    salespage.cpp \
    billstab.cpp \
    customerspage.cpp \
    roomstab.cpp \
    reportview.cpp \
    rateinput.cpp \
    financepage.cpp \
    startup.cpp

RESOURCES += theme.qrc
