#ifndef SAILTOILET_TEXTSANITIZER_H
#define SAILTOILET_TEXTSANITIZER_H

// TextSanitizer: the single chokepoint every untrusted string (OSM tag
// values, and any diagnostic text allowed near a log) passes through before
// it is stored, formatted or displayed.
//
// Pure: no I/O, no state, no locale dependency. Callers are OverpassParser
// (per-tag length caps) and OverpassClient (debug-only, 120 chars).
//
// What clean() removes and why:
//
//   U+0000-U+001F   C0 controls. \n, \t and \r become ONE space (so a
//                   multi-line description stays readable); everything else
//                   (including U+001B ESC, i.e. ANSI escape sequences that
//                   would repaint a terminal or a naive log viewer) is
//                   dropped outright.
//   U+007F          DEL.
//   U+0080-U+009F   C1 controls (CSI at U+009B is a one-code-point ANSI
//                   escape introducer).
//   U+2028, U+2029  Line/paragraph separators — a "newline" that most
//                   single-line widgets and log formats do not expect.
//   U+061C, U+200E, U+200F, U+202A-U+202E, U+2066-U+2069
//                   Explicit bidi controls: an RLO in a tag value visually
//                   reverses the text after it, so a malicious OSM edit
//                   could make a paid toilet read as free.
//   U+200B, U+FEFF, U+2060
//                   Zero-width space / BOM / word joiner: invisible
//                   characters used to pad a string past a visual check or
//                   to defeat equality comparisons.
//
// What clean() keeps:
//
//   U+200C, U+200D  ZWNJ and ZWJ. Persian, Arabic and many Indic scripts
//                   need them, and ZWJ holds emoji sequences together. They
//                   have no reordering power.
//
// Then: runs of whitespace collapse to a single space, the result is
// trimmed, and it is truncated to `maxLen` on a GRAPHEME boundary
// (QTextBoundaryFinder) so a surrogate pair or a base+combining-mark
// sequence is never cut in half. An empty result is returned as a null
// QString, which the store writes as SQL NULL ("tag absent").

#include <QString>

class TextSanitizer
{
public:
    // maxLen is a maximum length in QChars (UTF-16 code units) that is then
    // rounded DOWN to the nearest grapheme boundary, so the result is never
    // longer than maxLen and never ends mid-character.
    // maxLen <= 0 returns a null QString.
    static QString clean(const QString &value, int maxLen);

private:
    TextSanitizer();
};

#endif // SAILTOILET_TEXTSANITIZER_H
