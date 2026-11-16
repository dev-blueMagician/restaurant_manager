# Include this to link a program against rmcore. Include use_app.pri first if the program also uses rmapp,
# because the linker needs rmapp before rmcore.

QT += sql
INCLUDEPATH += $$RM_ROOT/src/core
LIBS += -L$$RM_BUILD/lib -lrmcore
win32: LIBS += -lbcrypt -ladvapi32
PRE_TARGETDEPS += $$RM_BUILD/lib/librmcore.a
