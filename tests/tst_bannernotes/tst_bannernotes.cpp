// MainPage's four StatusBanner notes as keyed showings, tested against the
// real qml/components/BannerNotes.qml in a real QQmlEngine.
//
// The key invariant: no sequence of Dismiss taps can permanently suppress
// the "Saved results were reset" notice, which exists so a user learns their
// saved results are gone.
//
// BannerNotes.qml is a QtObject importing only QtQuick 2.0, so no stub
// singleton, Silica, scene graph or QGuiApplication is needed; the first test
// pins that.
//
// Everything here drives a QML object by name, and Qt fails such calls
// quietly: setProperty() with a misspelt name just adds a dynamic property
// and returns false. So every write goes through TST_SET (checks the return),
// every read through readVar() (fails on an invalid QVariant),
// dismissCurrent() is invoked with its return checked, and a message handler
// turns the QML engine's own diagnostics into failures (see
// isEngineWiringFailure()).

#include <QtTest>
#include <QByteArray>
#include <QFile>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSet>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include "support/BakedPaths.h"   // guards the baked QML path
#include "support/TestWiring.h"

namespace {

QString componentPath()
{
    return QStringLiteral(SAILTOILET_QML_DIR) + QStringLiteral("/components/BannerNotes.qml");
}

// QML engine messages that mean the object was driven by a name that does
// not exist, or that the QML faulted. Any message naming BannerNotes.qml
// counts too: the file is clean and the engine should say nothing about it.
// The "No such slot/signal/method" shapes are left to TestWiring's handler,
// which this one chains to.
bool isEngineWiringFailure(const QString &m)
{
    return m.contains(QLatin1String("Cannot assign to non-existent property"))
        || m.contains(QLatin1String("Cannot assign to read-only property"))
        || m.contains(QLatin1String("Unable to assign"))
        || m.contains(QLatin1String("is not a function"))
        || m.contains(QLatin1String("ReferenceError"))
        || m.contains(QLatin1String("TypeError"))
        || m.contains(QLatin1String("SyntaxError"))
        || m.contains(QLatin1String("QQmlComponent"))
        || m.contains(QLatin1String("BannerNotes.qml"));
}

QtMessageHandler g_chained = Q_NULLPTR;

void engineMessageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    // In a QtTest binary the chained default handler prints nothing, so print
    // here to keep failures diagnosable.
    fprintf(stderr, "[engine] %s\n", qPrintable(msg));
    if (isEngineWiringFailure(msg)) {
        const QByteArray text =
            QByteArray("QML engine reported a silent wiring failure (MIT-WIR-01(f)): ")
            + msg.toLocal8Bit();
        QTest::qFail(text.constData(), ctx.file ? ctx.file : "tst_bannernotes.cpp",
                     ctx.file ? ctx.line : 0);
    }
    if (g_chained)
        g_chained(type, ctx, msg);   // -> TestWiring's handler
}

QString setFailure(const char *name)
{
    return QStringLiteral(
               "setProperty(\"%1\") returned FALSE: BannerNotes.qml has no such "
               "property, so this write silently added a dynamic property and "
               "changed nothing the QML can see (MIT-WIR-01(f))")
        .arg(QLatin1String(name));
}

const char *const kSavedText = "Showing saved results, updated 2 minutes ago";
const char *const kResetText = "Saved results were reset";

} // namespace

// A macro so QVERIFY2 reports the caller's line.
#define TST_SET(obj, name, variant) \
    QVERIFY2((obj)->setProperty(name, variant), qPrintable(setFailure(name)))

class tst_bannernotes : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    // 1. imports
    void componentImportsQtQuickOnlyAndNeverLogs();
    // 2. saved-results note dismissal
    void savedNoteIsShownAndDismissClearsIt();
    void dismissCurrentReturnsEmptyWhenNothingIsShowing();
    // 3. dismiss sequences vs the storage-reset notice
    void dismissThenStorageResetShowsTheNotice_sequence1();
    void secondStorageResetIsANewShowing_sequence2();
    void savedThenErrorDismissedThenStorageResetShowsTheNotice_sequence3();
    void noDismissSequenceCanPermanentlySuppressTheResetNotice();
    // 4. saved note re-arming
    void savedNoteReArmsWhenFetchedAtChanges();
    void savedNoteReArmsWhenItGoesInactiveAndBack();
    // 5. error note re-arming
    void errorNoteReArmsOnADifferentErrorText();
    void errorNoteReArmsOnTheSameErrorTextAfterItWasCleared();
    // 6. one dismiss, one showing
    void oneDismissSuppressesExactlyOneShowing();
    // 7. reverse direction
    void dismissingTheErrorNoteDoesNotSuppressTheSavedNote();
    // 8. priority
    void priorityOrderIsLocalThenErrorThenResetThenSaved();
    // 9. keys
    void everyCandidateHasANonEmptyKey_data();
    void everyCandidateHasANonEmptyKey();

private:
    QObject *create(QString *errors);
    QVariant readVar(const char *name) const;
    QString bannerText() const;
    QString bannerKind() const;
    QVariantList candidates() const;
    QString dismiss();
    void giveSavedNote(qlonglong fetchedAtUtc);

    QQmlEngine *m_engine;
    QObject *m_obj;
};

// fixture: a fresh object per test function, and per data row.

void tst_bannernotes::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    // The component is read from a directory baked in at qmake time; fail if
    // it is not in this tree.
    TST_VERIFY_BAKED_DIR(SAILTOILET_QML_DIR, "qml");
    g_chained = qInstallMessageHandler(&engineMessageHandler);     // + the QML engine's own messages
    m_engine = new QQmlEngine(this);
    m_obj = Q_NULLPTR;
    QVERIFY2(QFile::exists(componentPath()), qPrintable(componentPath()));
}

QObject *tst_bannernotes::create(QString *errors)
{
    QQmlComponent component(m_engine, QUrl::fromLocalFile(componentPath()));
    if (component.isError()) {
        if (errors) *errors = component.errorString();
        return Q_NULLPTR;
    }
    QObject *obj = component.create(m_engine->rootContext());
    if (!obj && errors) *errors = component.errorString();
    return obj;
}

void tst_bannernotes::init()
{
    QString errors;
    m_obj = create(&errors);
    QVERIFY2(m_obj, qPrintable(errors));
    // The defaults: nothing on screen, no candidates, no dismissals.
    QCOMPARE(bannerText(), QString());
    QCOMPARE(bannerKind(), QString());
    QCOMPARE(candidates().size(), 0);
}

void tst_bannernotes::cleanup()
{
    delete m_obj;
    m_obj = Q_NULLPTR;
}

// checked accessors

// property() returns an invalid QVariant for a missing name, whose toString()
// is "", which is also the legitimate `text` when nothing shows. Without this
// check, renaming `text` in the QML would leave those assertions passing.
QVariant tst_bannernotes::readVar(const char *name) const
{
    const QVariant v = m_obj->property(name);
    if (!v.isValid()) {
        const QByteArray text =
            QByteArray("property(\"") + name
            + "\") is INVALID: BannerNotes.qml has no such property, so every "
              "assertion on it would compare against a default (MIT-WIR-01(f))";
        QTest::qFail(text.constData(), __FILE__, __LINE__);
    }
    return v;
}

QString tst_bannernotes::bannerText() const { return readVar("text").toString(); }
QString tst_bannernotes::bannerKind() const { return readVar("currentKind").toString(); }

QVariantList tst_bannernotes::candidates() const
{
    QVariant v = readVar("candidates");
    if (v.userType() == qMetaTypeId<QJSValue>())
        v = v.value<QJSValue>().toVariant();
    if (v.type() != QVariant::List) {
        QTest::qFail("candidates is not a list -- the QML's candidate table changed shape",
                     __FILE__, __LINE__);
        return QVariantList();
    }
    return v.toList();
}

// Invoked by name, so invokeMethod()'s return is checked as well.
QString tst_bannernotes::dismiss()
{
    QVariant ret;
    const bool invoked = QMetaObject::invokeMethod(m_obj, "dismissCurrent",
                                                   Q_RETURN_ARG(QVariant, ret));
    if (!invoked) {
        QTest::qFail("QMetaObject::invokeMethod(\"dismissCurrent\") returned FALSE: "
                     "BannerNotes.qml has no such method, so nothing was dismissed "
                     "and the assertions below would be vacuous (MIT-WIR-01(f))",
                     __FILE__, __LINE__);
        return QString();
    }
    return ret.toString();
}

void tst_bannernotes::giveSavedNote(qlonglong fetchedAtUtc)
{
    TST_SET(m_obj, "savedText", QVariant(QLatin1String(kSavedText)));
    TST_SET(m_obj, "savedFetchedAtUtc", QVariant(fetchedAtUtc));
    TST_SET(m_obj, "savedActive", QVariant(true));
}

// 1. BannerNotes.qml imports only QtQuick 2.0, which is what lets a host
//    engine load it with no stub and no Silica.
void tst_bannernotes::componentImportsQtQuickOnlyAndNeverLogs()
{
    QFile f(componentPath());
    QVERIFY2(f.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(componentPath()));
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));

    QStringList imports;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t.startsWith(QLatin1String("import "))) imports << t;
    }
    QCOMPARE(imports, QStringList() << QStringLiteral("import QtQuick 2.0"));

    // No console.* anywhere.
    for (int i = 0; i < lines.size(); ++i)
        QVERIFY2(!lines.at(i).contains(QLatin1String("console.")), qPrintable(lines.at(i)));
}

// 2. Dismiss on the saved-results note actually dismisses it.
void tst_bannernotes::savedNoteIsShownAndDismissClearsIt()
{
    giveSavedNote(1726000000000LL);
    QCOMPARE(bannerText(), QString::fromLatin1(kSavedText));
    QCOMPARE(bannerKind(), QStringLiteral("saved"));

    // MainPage binds `message: notes.text`, so a dismissal that does not
    // notify is a Dismiss button that does nothing. (A QML-declared NOTIFY
    // signal has no C++ member, so the SIGNAL() form is used and checked.)
    QSignalSpy textChanged(m_obj, SIGNAL(textChanged()));
    TST_VERIFY_SPY(textChanged);

    QCOMPARE(dismiss(), QStringLiteral("saved"));
    QCOMPARE(bannerText(), QString());
    QCOMPARE(bannerKind(), QString());
    QVERIFY2(textChanged.count() >= 1, "text did not notify, so the page's banner would not update");

    // Dismissing again does nothing and says so.
    QCOMPARE(dismiss(), QString());
}

void tst_bannernotes::dismissCurrentReturnsEmptyWhenNothingIsShowing()
{
    QCOMPARE(bannerKind(), QString());
    QCOMPARE(dismiss(), QString());   // "" -> the page clears no source
    QCOMPARE(bannerText(), QString());
}

// 3. Dismiss sequences: an invariant over sequences, not a flag.

// Sequence 1: dismiss whatever is showing -> resetCount 0 -> 1 -> shown.
void tst_bannernotes::dismissThenStorageResetShowsTheNotice_sequence1()
{
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    giveSavedNote(1726000000000LL);
    QCOMPARE(dismiss(), QStringLiteral("saved"));
    QCOMPARE(bannerKind(), QString());

    TST_SET(m_obj, "resetCount", QVariant(1));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));
    QCOMPARE(bannerText(), QString::fromLatin1(kResetText));
}

// Sequence 2: dismiss -> resetCount 1 -> 2 -> shown again. A different reset
// event is a different showing: key "reset:2" != "reset:1".
void tst_bannernotes::secondStorageResetIsANewShowing_sequence2()
{
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    TST_SET(m_obj, "resetCount", QVariant(1));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));

    QCOMPARE(dismiss(), QStringLiteral("reset"));
    QCOMPARE(bannerKind(), QString());

    TST_SET(m_obj, "resetCount", QVariant(2));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));
    QCOMPARE(bannerText(), QString::fromLatin1(kResetText));

    // ...and the third, and the fourth.
    QCOMPARE(dismiss(), QStringLiteral("reset"));
    TST_SET(m_obj, "resetCount", QVariant(3));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));
}

// Sequence 3: saved note dismissed, then an error arrives and is dismissed,
// then a storage reset arrives: the reset notice must show.
void tst_bannernotes::savedThenErrorDismissedThenStorageResetShowsTheNotice_sequence3()
{
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    giveSavedNote(1726000000000LL);
    QCOMPARE(dismiss(), QStringLiteral("saved"));

    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("Network unavailable")));
    QCOMPARE(bannerKind(), QStringLiteral("error"));
    QCOMPARE(dismiss(), QStringLiteral("error"));
    TST_SET(m_obj, "errorText", QVariant(QString()));     // what dismissError() does
    QCOMPARE(bannerKind(), QString());                    // saved is still dismissed

    TST_SET(m_obj, "resetCount", QVariant(1));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));
    QCOMPARE(bannerText(), QString::fromLatin1(kResetText));
}

// No sequence of dismisses can permanently suppress the "Saved results were
// reset" notice. Dismiss everything on sight over many rounds, with the other
// three sources flapping, and show that every new reset event still surfaces.
void tst_bannernotes::noDismissSequenceCanPermanentlySuppressTheResetNotice()
{
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    TST_SET(m_obj, "savedText", QVariant(QLatin1String(kSavedText)));
    TST_SET(m_obj, "savedFetchedAtUtc", QVariant(qlonglong(1726000000000LL)));

    for (int round = 0; round < 12; ++round) {
        // Noise: the other three sources come and go around the reset notice.
        TST_SET(m_obj, "localText", QVariant(QStringLiteral("local %1").arg(round)));
        TST_SET(m_obj, "errorText", QVariant(QStringLiteral("error %1").arg(round)));
        TST_SET(m_obj, "savedActive", QVariant(round % 2 == 0));

        // Dismiss everything on screen, the way a user hammering the button
        // would, clearing the sources the page clears (local, error).
        for (int guard = 0; guard < 8; ++guard) {
            const QString kind = dismiss();
            if (kind.isEmpty()) break;
            if (kind == QLatin1String("local"))
                TST_SET(m_obj, "localText", QVariant(QString()));
            else if (kind == QLatin1String("error"))
                TST_SET(m_obj, "errorText", QVariant(QString()));
        }
        QVERIFY2(bannerKind().isEmpty(),
                 qPrintable(QStringLiteral("round %1: something survived the dismissal burst: %2")
                                .arg(round).arg(bannerKind())));

        // ...and now a storage reset happens. It must be shown.
        TST_SET(m_obj, "resetCount", QVariant(round + 1));
        QVERIFY2(bannerKind() == QLatin1String("reset"),
                 qPrintable(QStringLiteral(
                                "round %1: storage reset #%2 was SUPPRESSED by an earlier Dismiss "
                                "(currentKind=\"%3\") -- this is BUG-09 / MIT-STO-05 silent data loss")
                                .arg(round).arg(round + 1).arg(bannerKind())));
        QCOMPARE(bannerText(), QString::fromLatin1(kResetText));
    }
}

// 4. The saved note's two re-arm edges.

// A new fetch is a new showing: key "saved:<fetchedAt>".
void tst_bannernotes::savedNoteReArmsWhenFetchedAtChanges()
{
    giveSavedNote(1726000000000LL);
    QCOMPARE(dismiss(), QStringLiteral("saved"));
    QCOMPARE(bannerKind(), QString());

    TST_SET(m_obj, "savedFetchedAtUtc", QVariant(qlonglong(1726000060000LL)));
    QCOMPARE(bannerKind(), QStringLiteral("saved"));
    QCOMPARE(bannerText(), QString::fromLatin1(kSavedText));

    // The age-bearing sentence re-evaluating each minute is NOT a new
    // showing: same key, still dismissed.
    QCOMPARE(dismiss(), QStringLiteral("saved"));
    TST_SET(m_obj, "savedText", QVariant(QStringLiteral("Showing saved results, updated 3 minutes ago")));
    QCOMPARE(bannerKind(), QString());
}

// The showing ended when the note went away, so the dismissal is forgotten —
// even though the key is identical.
void tst_bannernotes::savedNoteReArmsWhenItGoesInactiveAndBack()
{
    giveSavedNote(1726000000000LL);
    QCOMPARE(dismiss(), QStringLiteral("saved"));

    TST_SET(m_obj, "savedActive", QVariant(false));
    QCOMPARE(bannerKind(), QString());
    TST_SET(m_obj, "savedActive", QVariant(true));     // same savedFetchedAtUtc
    QCOMPARE(bannerKind(), QStringLiteral("saved"));
    QCOMPARE(bannerText(), QString::fromLatin1(kSavedText));
}

// 5. The error note's two re-arm edges.
void tst_bannernotes::errorNoteReArmsOnADifferentErrorText()
{
    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("A")));
    QCOMPARE(bannerKind(), QStringLiteral("error"));
    QCOMPARE(dismiss(), QStringLiteral("error"));
    TST_SET(m_obj, "errorText", QVariant(QString()));      // what dismissError() does
    QCOMPARE(bannerKind(), QString());

    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("B")));
    QCOMPARE(bannerKind(), QStringLiteral("error"));
    QCOMPARE(bannerText(), QStringLiteral("B"));
}

// The first showing ended when the source was cleared, so the same text is a
// new showing. (A cache keyed on the text would hide a repeating failure.)
void tst_bannernotes::errorNoteReArmsOnTheSameErrorTextAfterItWasCleared()
{
    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("A")));
    QCOMPARE(dismiss(), QStringLiteral("error"));
    TST_SET(m_obj, "errorText", QVariant(QString()));
    QCOMPARE(bannerKind(), QString());

    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("A")));
    QCOMPARE(bannerKind(), QStringLiteral("error"));
    QCOMPARE(bannerText(), QStringLiteral("A"));
}

// 6. One Dismiss suppresses one showing, and only that one.
void tst_bannernotes::oneDismissSuppressesExactlyOneShowing()
{
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    giveSavedNote(1726000000000LL);
    QCOMPARE(dismiss(), QStringLiteral("saved"));

    // An error arrives: NOT suppressed by the saved note's dismissal.
    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("Network unavailable")));
    QCOMPARE(bannerKind(), QStringLiteral("error"));
    QCOMPARE(bannerText(), QStringLiteral("Network unavailable"));

    // The error is dismissed and its source cleared...
    QCOMPARE(dismiss(), QStringLiteral("error"));
    TST_SET(m_obj, "errorText", QVariant(QString()));

    // ...and the saved note stays dismissed: its showing never ended.
    QCOMPARE(bannerKind(), QString());
    QCOMPARE(bannerText(), QString());
    QCOMPARE(candidates().size(), 1);          // it is still a candidate, just dismissed

    // A reset arrives: also not suppressed.
    TST_SET(m_obj, "resetCount", QVariant(1));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));
}

// 7. The reverse direction: dismissing the error does not suppress the saved
//    note.
void tst_bannernotes::dismissingTheErrorNoteDoesNotSuppressTheSavedNote()
{
    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("Network unavailable")));
    QCOMPARE(dismiss(), QStringLiteral("error"));
    QCOMPARE(bannerKind(), QString());

    // Go offline with a populated cache. The error source is deliberately
    // still set (and still dismissed) — the harder shape.
    giveSavedNote(1726000000000LL);
    QCOMPARE(bannerKind(), QStringLiteral("saved"));
    QCOMPARE(bannerText(), QString::fromLatin1(kSavedText));

    // And once the error source is cleared too, the saved note is unaffected.
    TST_SET(m_obj, "errorText", QVariant(QString()));
    QCOMPARE(bannerKind(), QStringLiteral("saved"));
}

// 8. Priority order: local, then error, then the storage-reset notice (above
//    the offline note because it explains why there are no saved results),
//    then the saved-results note.
void tst_bannernotes::priorityOrderIsLocalThenErrorThenResetThenSaved()
{
    TST_SET(m_obj, "localText", QVariant(QStringLiteral("Copied")));
    TST_SET(m_obj, "errorText", QVariant(QStringLiteral("Network unavailable")));
    TST_SET(m_obj, "resetText", QVariant(QLatin1String(kResetText)));
    TST_SET(m_obj, "resetCount", QVariant(1));
    giveSavedNote(1726000000000LL);

    QCOMPARE(candidates().size(), 4);
    QCOMPARE(bannerKind(), QStringLiteral("local"));
    QCOMPARE(bannerText(), QStringLiteral("Copied"));

    TST_SET(m_obj, "localText", QVariant(QString()));
    QCOMPARE(bannerKind(), QStringLiteral("error"));

    TST_SET(m_obj, "errorText", QVariant(QString()));
    QCOMPARE(bannerKind(), QStringLiteral("reset"));

    QCOMPARE(dismiss(), QStringLiteral("reset"));
    QCOMPARE(bannerKind(), QStringLiteral("saved"));
    QCOMPARE(bannerText(), QString::fromLatin1(kSavedText));

    QCOMPARE(dismiss(), QStringLiteral("saved"));
    QCOMPARE(bannerKind(), QString());
}

// 9. Every candidate has a non-empty, unique key, over all 16 combinations of
//    the four sources.
void tst_bannernotes::everyCandidateHasANonEmptyKey_data()
{
    QTest::addColumn<bool>("local");
    QTest::addColumn<bool>("error");
    QTest::addColumn<bool>("reset");
    QTest::addColumn<bool>("saved");

    for (int mask = 0; mask < 16; ++mask) {
        const bool l = (mask & 1) != 0;
        const bool e = (mask & 2) != 0;
        const bool r = (mask & 4) != 0;
        const bool s = (mask & 8) != 0;
        QByteArray name;
        name += (l ? 'L' : '-');
        name += (e ? 'E' : '-');
        name += (r ? 'R' : '-');
        name += (s ? 'S' : '-');
        QTest::newRow(name.constData()) << l << e << r << s;
    }
}

void tst_bannernotes::everyCandidateHasANonEmptyKey()
{
    QFETCH(bool, local);
    QFETCH(bool, error);
    QFETCH(bool, reset);
    QFETCH(bool, saved);

    TST_SET(m_obj, "localText", QVariant(local ? QStringLiteral("L") : QString()));
    TST_SET(m_obj, "errorText", QVariant(error ? QStringLiteral("E") : QString()));
    TST_SET(m_obj, "resetText", QVariant(QStringLiteral("R")));
    TST_SET(m_obj, "resetCount", QVariant(reset ? 1 : 0));
    TST_SET(m_obj, "savedText", QVariant(QStringLiteral("S")));
    TST_SET(m_obj, "savedFetchedAtUtc", QVariant(qlonglong(1726000000000LL)));
    TST_SET(m_obj, "savedActive", QVariant(saved));

    const int expected = (local ? 1 : 0) + (error ? 1 : 0) + (reset ? 1 : 0) + (saved ? 1 : 0);
    const QVariantList list = candidates();
    QCOMPARE(list.size(), expected);

    QSet<QString> keys;
    for (int i = 0; i < list.size(); ++i) {
        const QVariantMap entry = list.at(i).toMap();
        const QString key = entry.value(QStringLiteral("key")).toString();
        const QString kind = entry.value(QStringLiteral("kind")).toString();
        QVERIFY2(!key.isEmpty(),
                 qPrintable(QStringLiteral("candidate %1 (kind \"%2\") has NO key: a note "
                                           "without a key cannot be dismissed as one showing "
                                           "(AC-12.15)").arg(i).arg(kind)));
        QVERIFY2(!kind.isEmpty(),
                 qPrintable(QStringLiteral("candidate %1 (key \"%2\") has NO kind: the page "
                                           "could not tell which source to clear").arg(i).arg(key)));
        QVERIFY2(!keys.contains(key),
                 qPrintable(QStringLiteral("duplicate key \"%1\" in the candidate list: two "
                                           "notes would share one dismissal").arg(key)));
        keys.insert(key);
    }
    QCOMPARE(keys.size(), expected);

    // The visible note is always the first live candidate, in every combination.
    if (expected > 0)
        QCOMPARE(bannerText(), list.at(0).toMap().value(QStringLiteral("text")).toString());
    else
        QCOMPARE(bannerText(), QString());
}

// BannerNotes is a QtObject: no scene, no window, no QGuiApplication.
QTEST_GUILESS_MAIN(tst_bannernotes)
#include "tst_bannernotes.moc"
