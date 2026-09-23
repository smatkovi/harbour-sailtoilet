# Build-time half of the baked-path guard (runtime half: BakedPaths.h).
#
# qmake regenerates the Makefile when a .pro changes, but no object depends on
# the .pro, so changing a -D leaves the old value in the binary ("make:
# Nothing to be done"). This adds the suite's .pro, the root .pro (which holds
# VERSION) and these guard files to every object's prerequisites through
# build/rebuild-deps.pri. It only adds rebuilds; moc objects are not covered.

REBUILD_DEPS = \
    $$_PRO_FILE_ \
    $$PWD/../../harbour-sailtoilet.pro \
    $$PWD/baked-paths.pri \
    $$PWD/BakedPaths.h

include($$PWD/../../build/rebuild-deps.pri)
