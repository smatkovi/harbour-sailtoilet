# build/rebuild-deps.pri -- make every object of a .pro depend on extra files.
#
# Used by harbour-sailtoilet.pro, tests/support/baked-paths.pri and
# tools/hostcheck.pro so that editing a .pro (e.g. bumping VERSION, which is
# passed as -DAPP_VERSION) rebuilds the objects; otherwise make sees nothing
# changed and the binary keeps the old version string.
#
# Input: REBUILD_DEPS, the files every object must depend on. Include this
# file at the END of the .pro, after SOURCES is complete.
#
# For each SOURCES entry it adds a recipe-less extra target with
# .depends = REBUILD_DEPS; GNU make merges that with qmake's own rule. The
# link follows transitively. moc_*.o and qrc_*.o are not covered. It can
# only add rebuilds, never remove one.
#
# Qt 5.6-era qmake: no num_add() (5.8+), $$OBJECTS is empty at parse time,
# and a multi-name .target gets its spaces escaped -- hence one rule per
# object built with eval().

isEmpty(REBUILD_DEPS): error("rebuild-deps.pri: REBUILD_DEPS is empty. Set it to the files every object must depend on BEFORE including this file; a guard over an empty dependency set is not a guard (K-6, ADR-042).")
isEmpty(SOURCES): error("rebuild-deps.pri: SOURCES is empty, so this guard would cover nothing. Include this file at the END of the .pro, after SOURCES is complete (K-6, ADR-042).")

# Ensure OBJECTS_DIR ends in '/', or the rule would name obja.o, not obj/a.o.
REBUILD_DEPS_OBJDIR = $$OBJECTS_DIR
!isEmpty(REBUILD_DEPS_OBJDIR): REBUILD_DEPS_OBJDIR ~= s,([^/])$,\\1/,

REBUILD_DEPS_GUARDED =

for(rebuildSrc, SOURCES) {
    rebuildObj = $$basename(rebuildSrc)
    rebuildObj ~= s/\\.[A-Za-z]+$/.o/
    rebuildVar = $$rebuildObj
    rebuildVar ~= s/[^A-Za-z0-9]/_/g
    rebuildVar = rebuildDepsGuard_$$rebuildVar
    eval($${rebuildVar}.target = $${REBUILD_DEPS_OBJDIR}$$rebuildObj)
    eval($${rebuildVar}.depends = $$REBUILD_DEPS)
    eval(QMAKE_EXTRA_TARGETS += $$rebuildVar)
    REBUILD_DEPS_GUARDED += $$rebuildObj
}

# Two sources with the same basename give one object, so count it once.
REBUILD_DEPS_GUARDED = $$unique(REBUILD_DEPS_GUARDED)

message("rebuild-deps.pri [$$basename(_PRO_FILE_)]: guarded $$size(REBUILD_DEPS_GUARDED) object(s) against $$size(REBUILD_DEPS) file(s).")
