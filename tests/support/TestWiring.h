// Shared test-tree guards.
//
// TST_VERIFY_SPY(spy): a QSignalSpy built from a SIGNAL() signature that does
// not exist is silently invalid and makes every count() check pass vacuously.
// This asserts the spy attached. It does not `return`, so it also works in
// constructors, non-void helpers and lambdas.
//
// TST_INSTALL_WIRING_MESSAGE_HANDLER(): Qt reports a broken by-name
// connect()/invokeMethod() only as a warning. This handler turns such
// warnings into test failures; call it from initTestCase(). It chains to the
// previously installed handler. It also prints one "provenance:" line to
// stdout naming the -D paths the suite was built with; the host test runner
// fails any suite that prints none.
#ifndef TESTS_SUPPORT_TESTWIRING_H
#define TESTS_SUPPORT_TESTWIRING_H

#include <cstdio>

#include <QByteArray>
#include <QSignalSpy>
#include <QString>
#include <QtGlobal>
#include <QtTest>

namespace TestWiring {

inline QtMessageHandler *previousHandlerSlot()
{
    static QtMessageHandler handler = Q_NULLPTR;
    return &handler;
}

inline bool isBrokenWiringMessage(const QString &msg)
{
    // Qt 5's QMetaObject / QObject::connect diagnostics, all shapes.
    return msg.contains(QLatin1String("No such slot"))
        || msg.contains(QLatin1String("No such signal"))
        || msg.contains(QLatin1String("No such method"))
        || msg.contains(QLatin1String("no such signal"))
        || msg.contains(QLatin1String("no such slot"));
}

inline void wiringMessageHandler(QtMsgType type, const QMessageLogContext &ctx,
                                 const QString &msg)
{
    if (isBrokenWiringMessage(msg)) {
        const QByteArray text =
            QByteArray("Qt reported a broken by-name connection (MIT-WIR-01(f)): ")
            + msg.toLocal8Bit();
        QTest::qFail(text.constData(), ctx.file ? ctx.file : "TestWiring.h",
                     ctx.file ? ctx.line : 0);
    }
    QtMessageHandler previous = *previousHandlerSlot();
    if (previous)
        previous(type, ctx, msg);
}

// The macros are already string literals (the .pro files quote them), so they
// are used as-is rather than stringised.
inline const char *provenanceOf(const char *value)
{
    return value ? value : "(not defined)";
}

inline void printProvenanceOnce()
{
    // Once per process: the runner counts suites, not initTestCase() calls.
    static bool printed = false;
    if (printed) return;
    printed = true;

#ifdef SAILTOILET_SRC_ROOT
    const char *srcRoot = SAILTOILET_SRC_ROOT;
#else
    const char *srcRoot = Q_NULLPTR;
#endif
#ifdef SAILTOILET_SRC_DIR
    const char *srcDir = SAILTOILET_SRC_DIR;
#else
    const char *srcDir = Q_NULLPTR;
#endif
#ifdef SAILTOILET_QML_DIR
    const char *qmlDir = SAILTOILET_QML_DIR;
#else
    const char *qmlDir = Q_NULLPTR;
#endif
#ifdef APP_VERSION
    const char *appVersion = APP_VERSION;
#else
    const char *appVersion = Q_NULLPTR;
#endif

    std::printf("provenance: SAILTOILET_SRC_ROOT=%s SAILTOILET_SRC_DIR=%s "
                "SAILTOILET_QML_DIR=%s APP_VERSION=%s\n",
                provenanceOf(srcRoot), provenanceOf(srcDir),
                provenanceOf(qmlDir), provenanceOf(appVersion));
    std::fflush(stdout);
}

inline void installWiringMessageHandler()
{
    printProvenanceOnce();
    QtMessageHandler previous = qInstallMessageHandler(&wiringMessageHandler);
    if (previous != &wiringMessageHandler)
        *previousHandlerSlot() = previous;
}

inline bool verifySpy(const QSignalSpy &spy, const char *expr,
                      const char *file, int line)
{
    return QTest::qVerify(spy.isValid(), expr,
                          "QSignalSpy is INVALID -- the SIGNAL()/signal does not "
                          "exist on this object, so every count() assertion on it "
                          "passes vacuously (MIT-WIR-01(e))",
                          file, line);
}

} // namespace TestWiring

// Does not return: safe in constructors, helpers and lambdas.
#define TST_VERIFY_SPY(spy) \
    ((void)::TestWiring::verifySpy((spy), #spy ".isValid()", __FILE__, __LINE__))

// Pointer form, for spies held as QSignalSpy*.
#define TST_VERIFY_SPY_P(spyPtr) \
    ((void)::TestWiring::verifySpy(*(spyPtr), #spyPtr "->isValid()", __FILE__, __LINE__))

#define TST_INSTALL_WIRING_MESSAGE_HANDLER() \
    ::TestWiring::installWiringMessageHandler()

#endif // TESTS_SUPPORT_TESTWIRING_H
