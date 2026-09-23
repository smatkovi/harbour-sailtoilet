#ifndef SAILTOILET_LOGGING_H
#define SAILTOILET_LOGGING_H

// Every log statement in this app goes through one of these categories.
// Never log a coordinate, a bbox, a query key, a tag value, a response body,
// a request URL with a query, the PositionService "who" string, or a user
// setting. Allowed: enum values, counts, byte sizes, durations, HTTP status
// codes, error classes.
//
// All categories default to QtWarningMsg, so qCDebug() is a runtime no-op
// unless QT_LOGGING_RULES / SAILTOILET_DEBUG=1 enables it.

#include <QLoggingCategory>

// Qt 5.6: with QT_NO_DEBUG_OUTPUT the disabled qCDebug() takes a single
// parameter, so the printf-style form used here fails to preprocess. Newer
// Qt made it variadic; re-declare it the same way. Debug builds and
// Qt >= 5.9 are unaffected.
#if defined(QT_NO_DEBUG_OUTPUT) && QT_VERSION < QT_VERSION_CHECK(5, 9, 0)
#  undef qCDebug
#  define qCDebug(category, ...) QT_NO_QDEBUG_MACRO()
#endif

Q_DECLARE_LOGGING_CATEGORY(lcApp)
Q_DECLARE_LOGGING_CATEGORY(lcNet)
Q_DECLARE_LOGGING_CATEGORY(lcData)
Q_DECLARE_LOGGING_CATEGORY(lcMap)
Q_DECLARE_LOGGING_CATEGORY(lcLoc)
Q_DECLARE_LOGGING_CATEGORY(lcSearch)

// sailtoilet.diag: runtime-gated diagnostics.
//
// qDiag() statements are qCWarning()s, so they ship in the release binary and
// a shipped RPM can explain a blank screen. They run only when
// Diag::enabled() is true.
//
// The gate is a C++ boolean, not a logging filter rule, because
// QT_LOGGING_CONF and QT_LOGGING_RULES override rules set in code, so the
// environment could switch it on. Diag::enabled() reads SAILTOILET_DIAG once,
// compares it to the literal "1" and caches the answer.
//
// Diag lines may carry only enum values, booleans as %d, counts, byte sizes
// and whole seconds. Never coordinates, bboxes, query keys, radius or other
// settings, accuracy, timestamps, the "who" string, URLs, reason phrases,
// server- or tag-derived strings, or any %s. The set of statements is closed.
//
// lcDiag is referenced only in Logging.h / Logging.cpp; call sites use qDiag().
Q_DECLARE_LOGGING_CATEGORY(lcDiag)

namespace Diag {
// True iff SAILTOILET_DIAG was exactly "1" in the process environment the
// first time this was called. Read once, cached, never re-read.
bool enabled();
}

// `##__VA_ARGS__` (GNU comma swallowing, accepted by GCC) lets an
// argument-free statement compile.
#define qDiag(fmt, ...) \
    do { if (::Diag::enabled()) qCWarning(lcDiag, fmt, ##__VA_ARGS__); } while (0)

#endif // SAILTOILET_LOGGING_H
