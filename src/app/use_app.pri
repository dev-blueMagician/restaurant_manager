# Include this, before use_core.pri, to link a program against rmapp.

QT += widgets printsupport svg
INCLUDEPATH += $$RM_ROOT/src/app
LIBS += -L$$RM_BUILD/lib -lrmapp
PRE_TARGETDEPS += $$RM_BUILD/lib/librmapp.a
