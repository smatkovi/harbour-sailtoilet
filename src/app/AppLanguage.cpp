#include "AppLanguage.h"

#include <QCoreApplication>
#include <QLatin1String>

#include "Logging.h"

// FR-54 / ADR-066. See AppLanguage.h for the lookup order.
//
// This source file is ASCII on purpose: the endonyms are UTF-8 escape
// sequences decoded with QString::fromUtf8, so the bytes do not depend on the
// compiler's source or execution character set.

namespace AppLanguage {

namespace {

struct Entry {
    const char *code;
    const char *qmBaseName;   // MIT-STO-08(b): no '/', '\' or '.'
    const char *endonymUtf8;  // MIT-QML-21(a)
};

// Display order. The English catalogue's base name is also the one install()
// loads under every non-system choice.
const Entry kTable[] = {
    { "en", "harbour-sailtoilet",    "English" },
    { "es", "harbour-sailtoilet-es", "Espa\xc3\xb1ol" },
    { "ru", "harbour-sailtoilet-ru",
      "\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9" },
    { "sv", "harbour-sailtoilet-sv", "Svenska" },
};
const int kTableSize = int(sizeof(kTable) / sizeof(kTable[0]));

const char kEnglishCode[] = "en";
const char kEnglishBase[] = "harbour-sailtoilet";

// MIT-STO-08(a): no table code is longer than this; a longer stored value is
// rejected before any comparison.
const int kMaxStoredLength = 8;

// The contexts of translations/harbour-sailtoilet.ts. tst_translations holds
// this list equal to that file's <context> set.
const char *const kOwnContexts[] = {
    // QML
    "AboutPage",
    "CoverPage",
    "DetailPage",
    "MainPage",
    "MapPage",
    "OpeningHoursRow",
    "RadiusHeader",
    "SettingsPage",
    "StatusBanner",
    "ToiletDelegate",
    // C++
    "SearchController",
    "ToiletListModel",
    "UnitFormatter",
};
const int kOwnContextCount = int(sizeof(kOwnContexts) / sizeof(kOwnContexts[0]));

// Exact, case-sensitive. nullptr for "system" and anything unknown.
const Entry *findEntry(const QString &code)
{
    for (int i = 0; i < kTableSize; ++i) {
        if (code == QLatin1String(kTable[i].code))
            return &kTable[i];
    }
    return Q_NULLPTR;
}

bool isOwnContext(const char *context)
{
    if (!context)
        return false;
    for (int i = 0; i < kOwnContextCount; ++i) {
        if (qstrcmp(context, kOwnContexts[i]) == 0)
            return true;
    }
    return false;
}

// MIT-STO-08(b): the file name is always one of the table literals. The
// empty, non-null delimiter list turns off QTranslator's fuzzy truncation
// (a null list means "_."), so a missing file is a miss and never resolves
// to a shorter name. The call is qualified only so the MIT-STO-08(b) gate can
// pin it as the one load( token; it behaves exactly like translator->load().
bool loadCatalogue(QTranslator *translator, const char *baseName, const QString &qmDir)
{
    return translator->QTranslator::load(QLatin1String(baseName), qmDir,
                                         QStringLiteral(""), QStringLiteral(".qm"));
}

} // namespace

QStringList codes()
{
    QStringList out;
    for (int i = 0; i < kTableSize; ++i)
        out.append(QLatin1String(kTable[i].code));
    return out;
}

bool isChoice(const QString &value)
{
    return value == QLatin1String(kSystem) || findEntry(value) != Q_NULLPTR;
}

QString endonym(const QString &code)
{
    const Entry *entry = findEntry(code);
    return entry ? QString::fromUtf8(entry->endonymUtf8) : QString();
}

QString fromStored(const QVariant &stored)
{
    // type() is QVariant::StringList for "a,b" in an INI file, and Invalid
    // for an absent key.
    if (!stored.isValid() || stored.type() != QVariant::String)
        return QLatin1String(kSystem);
    const QString value = stored.toString();
    if (value.size() > kMaxStoredLength)
        return QLatin1String(kSystem);
    const Entry *entry = findEntry(value);
    return entry ? QString(QLatin1String(entry->code)) : QString(QLatin1String(kSystem));
}

const char *qmBaseName(const QString &code)
{
    const Entry *entry = findEntry(code);
    return entry ? entry->qmBaseName : Q_NULLPTR;
}

QStringList ownContexts()
{
    QStringList out;
    for (int i = 0; i < kOwnContextCount; ++i)
        out.append(QLatin1String(kOwnContexts[i]));
    return out;
}

OwnContextFallback::OwnContextFallback(QObject *parent)
    : QTranslator(parent)
{
}

QString OwnContextFallback::translate(const char *context, const char *sourceText,
                                      const char *disambiguation, int n) const
{
    Q_UNUSED(disambiguation);
    Q_UNUSED(n);
    // MIT-QML-21(d): only the app's own contexts, and only with the text the
    // caller passed in. A null context (qtTrId) or a platform context falls
    // through to the next translator.
    if (!isOwnContext(context))
        return QString();
    return QString::fromUtf8(sourceText);
}

bool OwnContextFallback::isEmpty() const
{
    return false;
}

bool install(QCoreApplication *app, const QString &code, const QString &qmDir)
{
    // The normal "system" case, and a re-check of a bad code: nothing to do,
    // nothing to say.
    const char *chosenBase = qmBaseName(code);
    if (!chosenBase)
        return false;

    // [0] fallback, [1] English, [2] chosen (absent for "en"). This is also
    // the install order, so the chosen catalogue is asked first.
    QTranslator *stack[3] = { Q_NULLPTR, Q_NULLPTR, Q_NULLPTR };
    bool ok = (app != Q_NULLPTR);

    if (ok) {
        stack[0] = new OwnContextFallback(app);
        stack[1] = new QTranslator(app);
        ok = loadCatalogue(stack[1], kEnglishBase, qmDir);
    }
    if (ok && code != QLatin1String(kEnglishCode)) {
        stack[2] = new QTranslator(app);
        ok = loadCatalogue(stack[2], chosenBase, qmDir);
    }

    for (int i = 0; ok && i < 3; ++i) {
        if (!stack[i])
            continue;
        const bool installed = QCoreApplication::installTranslator(stack[i]);
        Q_ASSERT(installed);
        ok = installed;
    }

    if (ok)
        return true;

    // MIT-STO-08(c): all or nothing. Qt 5's installTranslator() adds the
    // translator to the chain before it checks isEmpty() and returns false,
    // so every translator is removed, whether or not its install reported
    // success, before it is deleted. T0 alone serves.
    for (int i = 0; i < 3; ++i) {
        if (!stack[i])
            continue;
        QCoreApplication::removeTranslator(stack[i]);
        delete stack[i];
    }
    qCWarning(lcApp, "app language catalogue not loaded; following the system");
    return false;
}

} // namespace AppLanguage
