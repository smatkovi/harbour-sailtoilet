// RAII capture of Qt log messages for assertions.
//
// Records messages from every category (Qt's own included, e.g.
// "QIODevice::read: device not open"); categoryPrefix() filters to our own.
// It chains to the previously installed handler, so the wiring handler from
// TestWiring.h stays live during a capture.
//
// unexpected() lists every captured message that matches no allow() entry,
// and TST_VERIFY_NO_UNEXPECTED_LOG() fails the test naming them. Each allow()
// entry must give a reason; an entry with an empty reason allows nothing.
//
// Only one LogCapture may be alive at a time, or handlers would be restored
// out of order.
#ifndef TESTS_SUPPORT_LOGCAPTURE_H
#define TESTS_SUPPORT_LOGCAPTURE_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <QtTest>

namespace TestLog {

struct Entry {
    QtMsgType  type;
    QByteArray category;   // as Qt gave it: "default" for an uncategorised qWarning()
    QString    message;
};

struct AllowRule {
    QByteArray category;   // "" == any category
    QString    pattern;    // "" == any message in that category
    QString    reason;     // required; an empty reason is a failure
};

// Header-only state. Qt 5.6 / C++11 baseline: no inline variables, so the
// storage lives in function-local statics behind inline accessors.
inline QtMessageHandler *previousHandlerSlot()
{
    static QtMessageHandler handler = Q_NULLPTR;
    return &handler;
}

inline QList<Entry> *entryList()
{
    static QList<Entry> entries;
    return &entries;
}

inline QList<AllowRule> *ruleList()
{
    static QList<AllowRule> rules;
    return &rules;
}

inline int *depthSlot()
{
    static int depth = 0;
    return &depth;
}

// Chains to whatever handler was installed before it.
inline void captureHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    Entry entry;
    entry.type = type;
    entry.category = QByteArray(ctx.category ? ctx.category : "");
    entry.message = msg;
    entryList()->append(entry);

    QtMessageHandler previous = *previousHandlerSlot();
    if (previous) {
        previous(type, ctx, msg);
    }
}

inline bool entryIsAllowed(const Entry &entry)
{
    const QList<AllowRule> &rules = *ruleList();
    for (int i = 0; i < rules.size(); ++i) {
        const AllowRule &rule = rules.at(i);
        if (rule.reason.isEmpty()) {
            continue;          // an unjustified entry allows nothing
        }
        if (!rule.category.isEmpty() && rule.category != entry.category) {
            continue;
        }
        if (!rule.pattern.isEmpty() && !entry.message.contains(rule.pattern)) {
            continue;
        }
        return true;
    }
    return false;
}

// RAII so an early return from QVERIFY can never leave the handler installed.
class LogCapture
{
public:
    LogCapture()
    {
        // qFail() does not return, so construction still completes consistently.
        if (*depthSlot() != 0) {
            QTest::qFail("LogCapture nested: a second capture was constructed while one was "
                         "still alive, which would restore the message handlers out of order",
                         __FILE__, __LINE__);
        }
        *depthSlot() += 1;
        entryList()->clear();
        ruleList()->clear();
        *previousHandlerSlot() = qInstallMessageHandler(captureHandler);
    }

    ~LogCapture()
    {
        qInstallMessageHandler(*previousHandlerSlot());
        *previousHandlerSlot() = Q_NULLPTR;
        *depthSlot() -= 1;
    }

    // category: exact, or "" for any. pattern: substring, or "" for any.
    // reason: required; an empty reason allows nothing and reports itself.
    void allow(const char *category, const char *pattern, const char *reason)
    {
        AllowRule rule;
        rule.category = QByteArray(category ? category : "");
        rule.pattern  = QString::fromLatin1(pattern ? pattern : "");
        rule.reason   = QString::fromLatin1(reason ? reason : "");
        if (rule.reason.isEmpty()) {
            QTest::qFail("LogCapture::allow() called with an empty reason -- every allowlist "
                         "entry must say why the message is acceptable",
                         __FILE__, __LINE__);
        }
        ruleList()->append(rule);
    }

    QList<Entry> entries() const { return *entryList(); }

    QStringList messages() const
    {
        QStringList out;
        const QList<Entry> &all = *entryList();
        for (int i = 0; i < all.size(); ++i) {
            out << all.at(i).message;
        }
        return out;
    }

    // Only messages from categories starting with `prefix` (e.g. our own).
    QStringList categoryPrefix(const char *prefix) const
    {
        QStringList out;
        const QByteArray want(prefix ? prefix : "");
        const QList<Entry> &all = *entryList();
        for (int i = 0; i < all.size(); ++i) {
            if (all.at(i).category.startsWith(want)) {
                out << all.at(i).message;
            }
        }
        return out;
    }

    int countContaining(const QString &needle) const
    {
        int n = 0;
        const QList<Entry> &all = *entryList();
        for (int i = 0; i < all.size(); ++i) {
            if (all.at(i).message.contains(needle)) {
                ++n;
            }
        }
        return n;
    }

    QString lastContaining(const QString &needle) const
    {
        const QList<Entry> &all = *entryList();
        for (int i = all.size() - 1; i >= 0; --i) {
            if (all.at(i).message.contains(needle)) {
                return all.at(i).message;
            }
        }
        return QString();
    }

    // Every captured message matching no allowlist entry, rendered
    // "<category>: <message>" so a failure names where it came from.
    QStringList unexpected() const
    {
        QStringList out;
        const QList<Entry> &all = *entryList();
        for (int i = 0; i < all.size(); ++i) {
            if (!entryIsAllowed(all.at(i))) {
                out << (QString::fromLatin1(all.at(i).category) + QLatin1String(": ")
                        + all.at(i).message);
            }
        }
        return out;
    }

private:
    Q_DISABLE_COPY(LogCapture)
};

inline bool verifyNoUnexpected(const LogCapture &capture, const char *expr,
                               const char *file, int line)
{
    const QStringList offenders = capture.unexpected();
    const QByteArray detail =
        QByteArray("message(s) outside the stated allowlist (MIT-NET-11(i)): ")
        + offenders.join(QLatin1String(" | ")).toLocal8Bit();
    return QTest::qVerify(offenders.isEmpty(), expr, detail.constData(), file, line);
}

} // namespace TestLog

// Fails the current test function, naming every message that matched no
// allowlist entry. Does not return: usable in helpers and lambdas.
#define TST_VERIFY_NO_UNEXPECTED_LOG(capture) \
    ((void)::TestLog::verifyNoUnexpected((capture), #capture ".unexpected().isEmpty()", \
                                         __FILE__, __LINE__))

#endif // TESTS_SUPPORT_LOGCAPTURE_H
