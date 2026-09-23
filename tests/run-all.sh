#!/bin/bash
# Build and run every host-Qt test suite under tests/.
#
# Ported from harbour-sailtide's tests/run-all.sh (same author; MIT licensed
# there, GPLv3 here as part of this application).
#
#   tests/run-all.sh                             all suites
#   tests/run-all.sh tst_geomath tst_opening...  only these
#   tests/run-all.sh --sanitize [suites...]      under ASan + UBSan
#   tests/run-all.sh --werror [suites...]        warnings are errors (CI does this)
#
# Each tests/tst_*/ is a standalone qmake project that builds against a plain
# host Qt 5 -- no Sailfish SDK, no Silica, no sailfishapp. src/main.cpp is the
# one file no suite can touch, being the only one that needs <sailfishapp.h>.
#
# tst_positionservice is skipped by default: it links QtPositioning and is
# meant for the Sailfish SDK build engine. Set RUN_POSITIONSERVICE=1 to
# include it on a host that has Qt 5 Positioning.
set -u
root="$(cd "$(dirname "$0")/.." && pwd)"

# --sanitize: rebuild and run everything under AddressSanitizer and
# UndefinedBehaviorSanitizer (the parsers read untrusted network JSON).
#
# Suites build in place (tests/<suite>/) because each checks that its binary
# sits in this tree (tests/support/BakedPaths.h). Each suite records the mode
# it was built in (.run-all-mode) and is rebuilt when the mode changes.
sanitize=0
werror=0
while [ "$#" -gt 0 ]; do
  case "$1" in
    --werror)
                # Warnings as errors. CI passes this; local runs and the Sailfish SDK
                # build do not.
        werror=1
        shift
        ;;
    --sanitize)
        sanitize=1
        # Qt's offscreen plugin leaks a few objects at exit on some Qt builds;
        # those are suppressed by name (see the file). Leak detection stays on.
        export LSAN_OPTIONS="suppressions=$root/tests/lsan-suppressions.txt:print_suppressions=0"
        shift
        ;;
    --)
        shift
        break
        ;;
    -*)
        echo "error: unknown option: $1" >&2
        exit 2
        ;;
    *)
        break
        ;;
  esac
done

# `qmake` on a current distro is frequently Qt 6, which cannot build these.
# Prefer the explicitly-versioned name wherever the distro provides one.
if command -v qmake-qt5 >/dev/null 2>&1; then
    QMAKE=qmake-qt5
elif command -v qmake >/dev/null 2>&1; then
    QMAKE=qmake
else
    echo "error: no qmake found -- install the Qt 5 development tools" >&2
    exit 1
fi

# Suites that create a QGuiApplication need the offscreen platform, no
# platform theme, and no display variables: the gtk3 theme plugin connects to
# $DISPLAY on its own and aborts with "cannot open display".
export QT_QPA_PLATFORM=offscreen
export QT_QPA_PLATFORMTHEME=
unset DISPLAY WAYLAND_DISPLAY

suites=()
if [ "$#" -gt 0 ]; then
    suites=("$@")
else
    for d in "$root"/tests/tst_*/; do
        [ -d "$d" ] || continue
        n="$(basename "$d")"
        if [ "$n" = tst_positionservice ] && [ "${RUN_POSITIONSERVICE:-0}" != 1 ]; then
            echo "skip: $n (needs the Sailfish SDK build engine; RUN_POSITIONSERVICE=1 to force)"
            continue
        fi
        suites+=("$n")
    done
fi

if [ "${#suites[@]}" -eq 0 ]; then
    echo "error: no test suites found under $root/tests/" >&2
    exit 1
fi

# Pre-flight: every Q_OBJECT class a suite compiles must have its header in
# that suite's HEADERS. Otherwise moc never runs over it and the link fails
# with "undefined reference to vtable" on some compilers (gcc 12) but not
# others (gcc 16).
check_moc_coverage() {
    local rc=0 pro dir cpp hdr headers
    for pro in "$root"/tests/tst_*/*.pro; do
        dir=$(dirname "$pro")
        headers=$(grep -oE '[^[:space:]]+\.h\b' "$pro" || true)
        for cpp in $(grep -oE '[^[:space:]]+\.cpp\b' "$pro" || true); do
            case "$(basename "$cpp")" in tst_*) continue ;; esac
            hdr="${cpp%.cpp}.h"
            [ -f "$dir/$hdr" ] || continue
            grep -q 'Q_OBJECT' "$dir/$hdr" || continue
            if ! printf '%s\n' "$headers" | grep -qxF "$hdr"; then
                echo "FAIL: $(basename "$pro"): $cpp declares Q_OBJECT, but"
                echo "      $hdr is not in HEADERS, so moc will not run over it."
                rc=1
            fi
        done
    done
    return $rc
}

# The converse: a Q_OBJECT header in HEADERS whose .cpp is NOT in SOURCES.
# Older gcc fails to link the moc output; newer gcc discards it.
check_moc_orphans() {
    local rc=0 pro dir hdr base
    for pro in "$root"/tests/tst_*/*.pro; do
        dir=$(dirname "$pro")
        body=$(grep -v '^[[:space:]]*#' "$pro")
        for hdr in $(printf '%s\n' "$body" | grep -oE '[^[:space:]]+\.h\b' || true); do
            base="${hdr%.h}"
            hdr="${hdr//\$\$PWD/$dir}"
            hdr="${hdr//\$\$SRC/$root/src}"
            case "$hdr" in /*) ;; *) hdr="$dir/$hdr" ;; esac
            [ -f "$hdr" ] || continue
            grep -q 'Q_OBJECT' "$hdr" || continue
            if ! printf '%s\n' "$body" | grep -qF "$(basename "$base").cpp"; then
                echo "FAIL: $(basename "$pro"): $(basename "$hdr") declares Q_OBJECT and is in HEADERS,"
                echo "      but $(basename "$base").cpp is not in SOURCES -- moc output will not link on gcc < 16."
                rc=1
            fi
        done
    done
    return $rc
}

if ! check_moc_orphans; then
    echo
    echo "moc orphan check failed -- fix the .pro files listed above." >&2
    exit 1
fi

if ! check_moc_coverage; then
    echo
    echo "moc coverage check failed -- fix the .pro files listed above." >&2
    exit 1
fi

passed=()
failed=()

for name in "${suites[@]}"; do
    pro="$root/tests/$name/$name.pro"
    if [ ! -f "$pro" ]; then
        echo "error: no such suite: $name (expected $pro)" >&2
        failed+=("$name")
        continue
    fi

    echo "=== $name"

    dir="$root/tests/$name"
    mode="sanitize=$sanitize werror=$werror"
    if [ -f "$dir/Makefile" ] && [ "$(cat "$dir/.run-all-mode" 2>/dev/null)" != "$mode" ]; then
        ( cd "$dir" && make -s distclean >/dev/null 2>&1 )
    fi
    qmake_args=()
    if [ "$werror" -eq 1 ]; then
        qmake_args+=("QMAKE_CXXFLAGS+=-Werror")
    fi
    if [ "$sanitize" -eq 1 ]; then
                # -fno-sanitize-recover=all makes UBSan abort instead of printing a
                # diagnostic and letting the test pass.
        qmake_args+=(
            "QMAKE_CXXFLAGS+=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1"
            "QMAKE_LFLAGS+=-fsanitize=address,undefined"
        )
    fi
    if ! ( cd "$dir" && "$QMAKE" "$pro" "${qmake_args[@]+"${qmake_args[@]}"}" >/dev/null && make -s ); then
        echo "FAILED TO BUILD: $name"
        failed+=("$name")
        continue
    fi
    printf '%s\n' "$mode" > "$dir/.run-all-mode"

    if ( cd "$dir" && "./$name" ); then
        passed+=("$name")
    else
        failed+=("$name")
    fi
done

echo
echo "passed: ${#passed[@]}    failed: ${#failed[@]}"

if [ "${#failed[@]}" -ne 0 ]; then
    printf 'FAILED: %s\n' "${failed[@]}"
    exit 1
fi
