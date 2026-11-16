# Common settings for the test programs. `mingw32-make check` runs them all; add TESTARGS="-o result.txt,txt" to
# write each program's results to result.txt in its build folder.

QT += testlib sql
CONFIG += console
CONFIG -= app_bundle

# Our own check target. qmake's `testcase` one runs the test through a /C/... shell script, which mingw32-make
# can't start. The Qt DLLs come from PATH and the plugins from qt.conf (qtconf.pri).
check.depends = first
check.commands = $$OUT_PWD/$${TARGET}.exe $(TESTARGS)
QMAKE_EXTRA_TARGETS += check

include($$RM_ROOT/common.pri)
include($$RM_ROOT/src/core/use_core.pri)

INCLUDEPATH += $$RM_ROOT/tests/support
HEADERS += $$RM_ROOT/tests/support/testsupport.h
SOURCES += $$RM_ROOT/tests/support/testsupport.cpp

include($$RM_ROOT/qtconf.pri)
