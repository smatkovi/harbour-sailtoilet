#include "TextSanitizer.h"

#include <QTextBoundaryFinder>

namespace {

// True for code points that are deleted outright.
// Every code point listed here is in the BMP and none of them is a
// surrogate, so a per-code-unit scan is safe: a supplementary character
// (e.g. an emoji, encoded as a high+low surrogate pair) can never be
// partially matched by any of these tests.
inline bool isDropped(ushort u)
{
    // C0 controls other than \n \t \r (those are mapped to a space by the
    // caller before this is consulted), plus DEL and the C1 block.
    if (u <= 0x001F) return true;
    if (u == 0x007F) return true;
    if (u >= 0x0080 && u <= 0x009F) return true;

    // Line/paragraph separators.
    if (u == 0x2028 || u == 0x2029) return true;

    // Explicit bidi controls. U+200C/U+200D are NOT here on purpose.
    if (u == 0x061C) return true;                    // ARABIC LETTER MARK
    if (u == 0x200E || u == 0x200F) return true;     // LRM, RLM
    if (u >= 0x202A && u <= 0x202E) return true;     // LRE RLE PDF LRO RLO
    if (u >= 0x2066 && u <= 0x2069) return true;     // LRI RLI FSI PDI

    // Invisible padding.
    if (u == 0x200B) return true;                    // ZERO WIDTH SPACE
    if (u == 0x2060) return true;                    // WORD JOINER
    if (u == 0xFEFF) return true;                    // BOM / ZWNBSP

    return false;
}

} // namespace

QString TextSanitizer::clean(const QString &value, int maxLen)
{
    if (maxLen <= 0 || value.isEmpty()) {
        return QString();
    }

    QString out;
    out.reserve(value.size());

    bool pendingSpace = false;   // a space is owed, but only if a keeper follows
    bool haveContent = false;    // suppresses the leading space (== trim front)

    for (int i = 0; i < value.size(); ++i) {
        const QChar ch = value.at(i);
        const ushort u = ch.unicode();

        // \n, \t, \r each become exactly one space (and then collapse with
        // any adjacent whitespace below).
        if (u == 0x000A || u == 0x0009 || u == 0x000D) {
            pendingSpace = true;
            continue;
        }
        if (isDropped(u)) {
            continue;
        }
        if (ch.isSpace()) {
            // Covers U+0020, NBSP, the U+2000 block, ideographic space, ...
            pendingSpace = true;
            continue;
        }

        if (pendingSpace && haveContent) {
            out.append(QLatin1Char(' '));
        }
        pendingSpace = false;
        out.append(ch);
        haveContent = true;
    }
    // A trailing pendingSpace is simply never flushed == trim back.

    if (out.isEmpty()) {
        return QString();
    }

    if (out.size() > maxLen) {
        // Grapheme-safe truncation: never split a surrogate pair, a
        // base+combining-mark cluster, or a ZWJ emoji sequence.
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, out);
        finder.setPosition(maxLen);
        if (!finder.isAtBoundary()) {
            finder.toPreviousBoundary();
        }
        int cut = finder.position();
        if (cut < 0) {
            cut = 0;
        }
        out.truncate(cut);
        // Truncation can expose a trailing space we introduced above.
        while (!out.isEmpty() && out.at(out.size() - 1).isSpace()) {
            out.chop(1);
        }
    }

    if (out.isEmpty()) {
        return QString();
    }
    return out;
}
