TEMPLATE = subdirs

SUBDIRS = core app main keygen tests

core.subdir = src/core

app.subdir = src/app
app.depends = core

main.subdir = src/main
main.depends = core app

keygen.subdir = keygen
keygen.depends = core

tests.subdir = tests
tests.depends = core app

OTHER_FILES += CLAUDE.md docs/REQUIREMENTS.md
