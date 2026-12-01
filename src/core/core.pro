# rmcore: every business rule, the database and the licence code. No Widgets (section 13).

TEMPLATE = lib
TARGET = rmcore
CONFIG += staticlib
QT = core sql

include($$RM_ROOT/common.pri)

DESTDIR = $$RM_BUILD/lib
INCLUDEPATH += $$PWD $$RM_ROOT/3rdparty/monocypher

HEADERS += \
    error.h \
    decimal.h \
    money.h \
    units.h \
    clock.h \
    datadir.h \
    csv.h \
    db/database.h \
    db/migrations.h \
    audit.h \
    settings.h \
    currencies.h \
    lists.h \
    ingredients.h \
    stock.h \
    stockcount.h \
    suppliers.h \
    orders.h \
    receipts.h \
    menu.h \
    sales.h \
    rooms.h \
    bills.h \
    customers.h \
    payments.h \
    expenses.h \
    texts.h \
    reports.h \
    backup.h \
    demodata.h \
    account.h \
    services.h \
    licence/crypto.h \
    licence/machinecode.h \
    licence/licence.h \
    licence/vendorkeyfile.h \
    licence/issuelog.h \
    licence/vendorpublickey.h

SOURCES += \
    decimal.cpp \
    money.cpp \
    units.cpp \
    clock.cpp \
    datadir.cpp \
    csv.cpp \
    db/database.cpp \
    db/migrations.cpp \
    audit.cpp \
    settings.cpp \
    currencies.cpp \
    lists.cpp \
    ingredients.cpp \
    stock.cpp \
    stockcount.cpp \
    suppliers.cpp \
    orders.cpp \
    receipts.cpp \
    menu.cpp \
    sales.cpp \
    rooms.cpp \
    bills.cpp \
    customers.cpp \
    payments.cpp \
    expenses.cpp \
    texts.cpp \
    reports.cpp \
    backup.cpp \
    demodata.cpp \
    account.cpp \
    services.cpp \
    licence/crypto.cpp \
    licence/machinecode.cpp \
    licence/licence.cpp \
    licence/vendorkeyfile.cpp \
    licence/issuelog.cpp \
    $$RM_ROOT/3rdparty/monocypher/monocypher.c \
    $$RM_ROOT/3rdparty/monocypher/monocypher-ed25519.c

RESOURCES += texts.qrc
