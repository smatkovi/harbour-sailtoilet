#ifndef SAILTOILET_APPLANGUAGE_H
#define SAILTOILET_APPLANGUAGE_H

// AppLanguage: the in-app language choice (FR-54, ADR-066).
//
// QtCore only, no Q_OBJECT, nothing visible to QML. Pure apart from
// install(), so the whole unit is host-testable.
//
// The stored value is a SELECTOR over the compiled table below, never a path
// (MIT-STO-08(a)/(b)): fromStored() maps anything that is not an exact table
// code to "system", and qmBaseName() maps a code to one of four string
// literals that contain no '/', '\' or '.'. The code itself is never
// concatenated into a file name.
//
// install() puts three translators above the one libsailfishapp installed
// for the system language (T0), all or nothing (MIT-STO-08(c),
// MIT-QML-21(d)). QCoreApplication asks the most recently installed
// translator first, so the lookup order is:
//
//   chosen catalogue  ->  English catalogue  ->  OwnContextFallback  ->  T0
//
// The English catalogue supplies the English plural forms (no literal
// "(s)"). OwnContextFallback answers the app's own contexts with their source
// text, so T0 never answers an app string in the system language. It answers
// nothing else, so platform strings (null-context qtTrId ids, Silica
// contexts) still reach T0.

#include <QString>
#include <QStringList>
#include <QTranslator>
#include <QVariant>

QT_BEGIN_NAMESPACE
class QCoreApplication;
QT_END_NAMESPACE

namespace AppLanguage {

// The follow-system choice. Not a table code: it loads nothing.
const char kSystem[] = "system";

// The 4 table codes in display order: en, es, ru, sv.
QStringList codes();

// True for "system" and the 4 table codes. Exact and case-sensitive.
bool isChoice(const QString &value);

// The language's own name for itself (MIT-QML-21(a)), e.g. "Svenska" for
// "sv". Empty for "system" and for anything that is not a table code.
QString endonym(const QString &code);

// MIT-STO-08(a): the only way a stored value becomes a code. Returns the
// code for an exact, case-sensitive table match of a QVariant::String of at
// most 8 characters, and "system" for everything else (absent, another type
// including the QStringList an INI comma produces, oversized, unknown).
QString fromStored(const QVariant &stored);

// MIT-STO-08(b): one of four string literals (no '/', '\' or '.'), or
// nullptr for "system" and for anything that is not a table code.
const char *qmBaseName(const QString &code);

// The 13 translation contexts of translations/harbour-sailtoilet.ts: the
// ten QML pages/components and the three C++ classes that call tr().
QStringList ownContexts();

// MIT-QML-21(d): answers an own context with the caller's source text (what
// Qt itself returns when no translator answers) and every other lookup,
// including a null context, with a null QString so the chain continues.
class OwnContextFallback : public QTranslator
{
public:
    explicit OwnContextFallback(QObject *parent = Q_NULLPTR);

    QString translate(const char *context, const char *sourceText,
                      const char *disambiguation = Q_NULLPTR,
                      int n = -1) const Q_DECL_OVERRIDE;

    // Never empty, so QCoreApplication::installTranslator() accepts it.
    bool isEmpty() const Q_DECL_OVERRIDE;
};

// Installs the translator stack for `code` from the package-owned `qmDir`.
//   - "system" or a non-table code: returns false, installs nothing, logs
//     nothing.
//   - Otherwise builds, parented to `app`, an OwnContextFallback, the English
//     catalogue and (for a code other than "en") the chosen catalogue, and
//     installs them in that order. If any load() or installTranslator()
//     fails, everything already installed is removed, all three are
//     deleted, one warning is logged and false is returned (MIT-STO-08(c)).
// Must be called on the thread that owns `app`, before any QML loads.
bool install(QCoreApplication *app, const QString &code, const QString &qmDir);

} // namespace AppLanguage

#endif // SAILTOILET_APPLANGUAGE_H
