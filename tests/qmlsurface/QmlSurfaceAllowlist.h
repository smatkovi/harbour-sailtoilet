#ifndef SAILTOILET_QMLSURFACEALLOWLIST_H
#define SAILTOILET_QMLSURFACEALLOWLIST_H

// The allowlist of what each QML-registered type exposes to QML.
//
// Qt exposes every public slot and Q_INVOKABLE of a registered object to QML
// by name, and every writable Q_PROPERTY as an assignment target. This table
// pins both sets, exactly, for every type AppGraph::registerQmlTypes() hands
// to QML, so a new public slot cannot quietly become a second way to trigger
// a query or a tile fetch.
//
// Inherited Qt meta-methods (below methodOffset()/propertyOffset(), e.g.
// QObject::deleteLater) are out of scope.
//
// tools/check-security-gates.sh also fails if AppGraph.cpp registers a type
// with no entry here, or if no test calls assertQmlSurface() for it.
// Header-only, C++11, QtCore only.

#include <QByteArray>
#include <QMetaMethod>
#include <QMetaObject>
#include <QMetaProperty>
#include <QSet>
#include <QString>
#include <QStringList>

namespace QmlSurface {

// A QSet<QByteArray> from a space-separated list.
inline QSet<QByteArray> names(const char *spaceSeparated)
{
    QSet<QByteArray> out;
    const QList<QByteArray> parts = QByteArray(spaceSeparated).split(' ');
    for (int i = 0; i < parts.size(); ++i) {
        const QByteArray n = parts.at(i).trimmed();
        if (!n.isEmpty()) {
            out.insert(n);
        }
    }
    return out;
}

// The public meta-methods QML can call by name: everything the class itself
// declares (index >= methodOffset()) that is Public and is a Slot or a
// Q_INVOKABLE Method. Signals and constructors are not part of this surface.
inline QSet<QByteArray> publicMethods(const QMetaObject &mo)
{
    QSet<QByteArray> out;
    for (int i = mo.methodOffset(); i < mo.methodCount(); ++i) {
        const QMetaMethod m = mo.method(i);
        if (m.access() != QMetaMethod::Public) {
            continue;
        }
        if (m.methodType() != QMetaMethod::Slot && m.methodType() != QMetaMethod::Method) {
            continue;
        }
        out.insert(m.name());
    }
    return out;
}

// The properties QML can assign to.
inline QSet<QByteArray> writableProperties(const QMetaObject &mo)
{
    QSet<QByteArray> out;
    for (int i = mo.propertyOffset(); i < mo.propertyCount(); ++i) {
        const QMetaProperty p = mo.property(i);
        if (p.isWritable()) {
            out.insert(QByteArray(p.name()));
        }
    }
    return out;
}

inline QStringList sortedNames(const QSet<QByteArray> &s)
{
    QStringList out;
    QSet<QByteArray>::const_iterator it = s.constBegin();
    for (; it != s.constEnd(); ++it) {
        out.append(QString::fromLatin1(*it));
    }
    out.sort();
    return out;
}

// Exact set equality both ways: an extra member is a widened surface, a
// missing one means the allowlist has gone stale.
inline void diffInto(const char *what,
                     const QSet<QByteArray> &actual,
                     const QSet<QByteArray> &expected,
                     QStringList *problems)
{
    const QStringList unexpected = sortedNames(actual - expected);
    if (!unexpected.isEmpty()) {
        problems->append(QString::fromLatin1("MIT-INP-09(c): unexpected %1 exposed to QML: %2")
                             .arg(QString::fromLatin1(what), unexpected.join(QStringLiteral(", "))));
    }
    const QStringList missing = sortedNames(expected - actual);
    if (!missing.isEmpty()) {
        problems->append(QString::fromLatin1("MIT-INP-09(c): allowlisted %1 no longer present: %2")
                             .arg(QString::fromLatin1(what), missing.join(QStringLiteral(", "))));
    }
}

// Fills *methods / *writableProps for `className`; false if the class has no
// entry.
inline bool allowlistFor(const QByteArray &className,
                         QSet<QByteArray> *methods,
                         QSet<QByteArray> *writableProps)
{
    if (className == "AppSettings") {
        *methods = names("setLastCentre clearLastCentre resetAll radiusOptions languageOptions sync");
        *writableProps = names("radiusMetres units filterWheelchair filterChangingTable "
                               "filterFree filterOpenNow lastCentreLat lastCentreLon "
                               "lastCentreManual language");
        return true;
    }
    if (className == "UnitFormatter") {
        *methods = names("distance compactDistance cardinal age coordinates geoUri");
        *writableProps = names("");
        return true;
    }
    if (className == "ClockService") {
        // Empty: setApplicationActive is a private slot and `active` is read-only.
        *methods = names("");
        *writableProps = names("");
        return true;
    }
    if (className == "PositionService") {
        *methods = names("acquire release");
        *writableProps = names("");
        return true;
    }
    // This table cannot see read-only properties or enums arriving or leaving
    // (retryPending, retryWaitText, lastManualOutcome, ManualOutcome).
    // tst_searchcontroller pins those against the meta-object instead.
    if (className == "SearchController") {          // QML name: ToiletSearch
        *methods = names("refresh cancel setManualCentre followDevice widenRadius "
                         "dismissError clearCache clearAllData requestStats "
                         "setListFlicking");
        *writableProps = names("");
        return true;
    }
    if (className == "ToiletListModel") {           // QML name: ToiletModel
        *methods = names("get rowFor clearFilters");
        *writableProps = names("");
        return true;
    }
    if (className == "CoverController") {
        *methods = names("next reset");
        *writableProps = names("");
        return true;
    }
    if (className == "MapController") {
        *methods = names("setViewport screenX screenY isVisible lonAt latAt "
                         "centerOn centreOn setZoom zoomIn zoomOut "
                         "beginPinch updatePinchScale endPinch");
        *writableProps = names("flicking");
        return true;
    }
    if (className == "TileLoader") {
        // cancelAll only. requestFetch/cancel are plain public methods,
        // setFlicking/resetViewportFailures are private slots. tilesPaused is
        // C++-only; tst_tileloader pins its absence.
        *methods = names("cancelAll");
        *writableProps = names("");
        return true;
    }
    if (className == "TileGridModel") {
        *methods = names("");
        *writableProps = names("");
        return true;
    }
    return false;
}

} // namespace QmlSurface

// Returns true when the type's QML-visible surface is exactly the allowlisted
// one; otherwise *why (if given) lists every problem:
//
//   QString why;
//   QVERIFY2(assertQmlSurface(TileLoader::staticMetaObject, &why), qPrintable(why));
inline bool assertQmlSurface(const QMetaObject &mo,
                             const QSet<QByteArray> &methods,
                             const QSet<QByteArray> &writableProps,
                             QString *why = 0)
{
    QStringList problems;
    QmlSurface::diffInto("public meta-method(s)", QmlSurface::publicMethods(mo), methods, &problems);
    QmlSurface::diffInto("writable propert(y/ies)", QmlSurface::writableProperties(mo),
                         writableProps, &problems);
    if (problems.isEmpty()) {
        return true;
    }
    if (why) {
        *why = QString::fromLatin1(mo.className()) + QStringLiteral(": ")
               + problems.join(QStringLiteral("; "));
    }
    return false;
}

// Table-driven overload: looks the expected sets up by mo.className(). A
// class with no entry fails.
inline bool assertQmlSurface(const QMetaObject &mo, QString *why = 0)
{
    QSet<QByteArray> methods;
    QSet<QByteArray> writableProps;
    if (!QmlSurface::allowlistFor(QByteArray(mo.className()), &methods, &writableProps)) {
        if (why) {
            *why = QString::fromLatin1(mo.className())
                   + QStringLiteral(": no MIT-INP-09(c) allowlist entry in "
                                    "tests/qmlsurface/QmlSurfaceAllowlist.h");
        }
        return false;
    }
    return assertQmlSurface(mo, methods, writableProps, why);
}

#endif // SAILTOILET_QMLSURFACEALLOWLIST_H
