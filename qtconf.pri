# Development builds only. This Qt's Qt5Core.dll still has the path of the machine Qt was built on compiled in
# (the installer's patch step never ran), so a program run from the build folder can't find Qt's plugins: the
# platform plugin and the SQLite driver. It then hangs on an error box. A qt.conf beside the program points Qt at
# the real install. Releases don't need it, because windeployqt copies the plugins next to the program.
#
# Include this after DESTDIR is set.

isEmpty(DESTDIR): RM_QTCONF_DIR = $$OUT_PWD
else: RM_QTCONF_DIR = $$DESTDIR
RM_QTCONF_LINES = "[Paths]" "Prefix=$$[QT_INSTALL_PREFIX]"
!mkpath($$RM_QTCONF_DIR): error("Can't create $$RM_QTCONF_DIR")
!write_file($$RM_QTCONF_DIR/qt.conf, RM_QTCONF_LINES): error("Can't write $$RM_QTCONF_DIR/qt.conf")
