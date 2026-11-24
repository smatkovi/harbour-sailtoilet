#!/bin/bash
# Guards the QtQuick 2.0 / Qt 5.6 QML baseline, and the MIT-QML-04/-05
# forbidden-construct list from docs/pipeline/THREAT_MODEL.md §7.
#
# WHY THIS EXISTS: the development host has Qt 5.15, so both the QML engine
# and qmllint happily accept types and properties that do not exist on the
# Sailfish device's Qt 5.6. The failure is invisible here and fatal there --
# the component simply fails to create, taking its whole page down. In the
# sibling project harbour-sailtide this happened three times (Image.mipmap
# being the third), each costing a build/deploy round trip to discover.
#
# Ported from harbour-sailtide/tools/check-qml-baseline.sh (MIT licence,
# same author), with the MIT-QML-04 and MIT-QML-05 sections added.
#
# Exits non-zero on any violation.
#
# CYCLE 5 (AC-12.5a(4), ADR-017). This preamble used to read "an absent or
# empty qml/ tree is SKIPPED, not failed: this gate runs while other work is
# still landing". That idiom is five shipped cycles stale, and a gate that
# passes silently when it can see nothing is the exact failure the cycle-5
# resolvability requirement was written against. An absent or empty qml/
# tree is now a FAILURE.
# MIT-QML-13(c) -- STRIPPED VERSUS RAW IS A DECISION, AND THE DEFAULT IS
# STRIPPED (cycle-6 stage-5 re-review, GATE-3; the clause was present only in
# the sibling script). Every rule below that reads a source file runs through
# strip_comments() unless its own site says otherwise IN ONE LINE, with a
# reason. The exceptions are enumerated here so the list is COUNTABLE rather
# than discoverable, and each is marked at its own site with the string
# "MIT-QML-13(c)":
#
#   RAW because stripping would blank the very text being checked:
#     - MIT-QML-05, image sources. strip_comments() does not track string
#       literals, so it truncates "image://theme/..." at the scheme's own
#       "//" -- the MIT-QML-13(e) residual, pinned as behaviour in
#       tools/fixtures/strip_comments.fixture.expected. Whole-line //
#       comments are filtered out instead.
#
#   RAW because the pattern is ANCHORED where a comment cannot reach:
#     - the QtQuick 2.0 import check. '^import QtQuick 2.0$' and
#       '^import QtQuick 2.<n>' both require column 0, which a '//' comment
#       line cannot produce. A block comment carrying a bare import at
#       column 0 would still match: fail-CLOSED, and loud.
#
#   RAW because a COMMENT IS THE DEFECT -- the form the MIT-QML-13(c) row
#   itself cites as correct:
#     - every closure_grep() rule over the qml/cover/ closure (MIT-POS-01
#       PositionService, MIT-QML-09 PositionDemand, AC-11.20a/OQ-12's
#       ClockService/nowUtc/OpenNow/ClosedNow, NG-25/MIT-POL-01's Timer,
#       AC-11.25/NG-28's raw record.<tag> reads). A comment naming one of
#       these identifiers on the cover is the SHAPE OF A FUTURE EDIT that
#       renders it; the reason is stated at the ClockService site and applies
#       to the whole function.
#     - NG-32's held-US-11 zero-counts for 'manualIndicator' and the struck
#       'Searching around the map centre' wording: in a HELD tree the file
#       must not carry the merge even as a note about one.
#     - MIT-QML-11(a) / AC-13.42's zero-counts over SearchOutcomeNote.qml:
#       that file's whole value is that the claim and the code agree, so a
#       token in a comment is a claim the file no longer holds.
#
# OTHER TRANSFORMATIONS IN THIS SCRIPT: the FR-27, FR-32 and BUG-27 python
# blocks each carry their own blank_comments()/blank_strings() pair. Those
# three ARE literal-aware (which is why the FR-32 reporter scan can blank
# string CONTENTS without losing the quotes), and each asserts its own
# line-and-length invariance AND ITS OWN SHAPE CENSUS, over its own corpus,
# before it classifies anything. FOUR SCANNERS, FOUR CORPORA, FOUR
# ASSERTIONS -- and none of them may be described as running over "the same
# corpus" as another, which is a sentence that stood here until cycle-6
# stage-5 round 3 and was false: the shell half reads qml/**/*.qml +
# src/search/SearchController.cpp + the (b2) fixture, the FR-27 block reads
# qml/**/*.qml + src/app/AppGraph.cpp + the fixture, the FR-32 block reads
# qml/**/*.qml + SearchController.{h,cpp} + the QmlSurfaceAllowlist + the
# fixture, and the CYCLE-8 BUG-27 block (FR-46 / NG-79, at the end of this
# file) reads qml/**/*.qml + every .qml under the SDK target sysroot's
# Sailfish/Silica/ + the fixture. That fourth corpus is the only one that
# reads the sysroot's QML SOURCES, and it reads them as TEXT: it derives the
# per-type touch floors and the Silica-private NAME SET from them and binds,
# evaluates and depends on nothing in them (NG-79).
#
# ONE DELIBERATE DEPARTURE, AT ONE SITE, WITH ITS REASON: the BUG-27 block's
# THREE _-PREFIXED LIMBS read comment-blanked but STRING-INTACT text, where
# every other classification in that block reads strings blanked as well. A
# Silica private named inside a string literal in this app's QML is either a
# `Binding { property: "_screenMargin" }` evasion or dead text, and both are
# things a human should look at, so that one scan FAILS CLOSED.
#
set -u
root="$(cd "$(dirname "$0")/.." && pwd)"
qml="$root/qml"
fail=0

if [ ! -d "$qml" ] || [ -z "$(find "$qml" -name '*.qml' -print -quit 2>/dev/null)" ]; then
  echo "FAIL: no .qml files under $qml -- every rule in this script would pass vacuously"
  echo "      (AC-12.5a(4): fail loud on absence; this preamble SKIP was retired in cycle 5)"
  exit 1
fi

# ---- THE ONE LEXICAL SCANNER THIS SCRIPT'S SHELL HALF OWNS --------------
#
# Strips comments so an explanatory comment naming a forbidden API does not
# trip the check that forbids it.
#
# STAGE-5 CORRECTION (cycle 4). This was `sed 's://.*::'`, which strips ONLY
# `//` line comments. Proving the rule non-vacuous at stage 5 showed that the
# §17.8.1(f) synthetic negative still passed in its BLOCK-comment form:
# wrapping the MIT-POL-10 guard in `/* ... */` left fd_arm=1, fd_eval=1,
# arm_ln<ev_ln and fd_setters=3, so EVERY MIT-POL-10 clause passed on a
# mitigation that had been disabled. The stage-4 fix closed `//` and left
# `/* */` open -- i.e. it closed half of the failure class it names. Both
# forms are now stripped.
#
# ONE PROGRAM, THREE MODES (cycle-6 stage-5 ROUND 3, MIT-QML-13(b1)(b2)(h)),
# selected by -v mode=:
#   strip       -- one output line per input line, comment content blanked
#   census      -- how many times each STATE was entered and each TRANSITION
#                  taken. (b1)'s non-vacuity guard and (b2)'s derived-fixture
#                  check both read this. The shape list is not a list; it IS
#                  the scanner, so a state added without a fixture case reads
#                  0 and FAILS BY NAME.
#   unhandled   -- MIT-QML-13(h): shapes this scanner has NO state for,
#                  counted in its own corpus on every run, failing closed.
#
# WHAT IT DOES NOT TRACK, STATED HERE BECAUSE IT IS LOAD-BEARING:
# STRING LITERALS. A `//` inside one truncates the line there, so
# `"image://theme/icon-m-location"` becomes `"image:`. That is
# MIT-QML-13(e)'s recorded residual -- live, bounded (it can HIDE a match,
# never invent one), pinned as BEHAVIOUR in the .expected, counted as a
# number on every run by the sibling script, and the reason MIT-QML-05's
# image-source rule is a RAW site. It is (e)'s, not (h)'s, and (h) is not a
# second home for it. What (h) DOES count is the shape that would make that
# residual run PAST the end of its line: a literal continued onto the next
# line with a trailing backslash.
#
# AND WHAT IT DELIBERATELY DOES NOT DO, WHICH IS THE OTHER SCANNER'S WHOLE
# CYCLE-7 CHANGE: THIS SCANNER GETS NO TRANSLATION-PHASE-2 PRE-PASS, AND
# THAT IS AN ASYMMETRY ON PURPOSE (ADR-034; THREAT_MODEL §7.15.9;
# ARCHITECTURE §20.8.1). tools/check-security-gates.sh's C scanner now
# splices backslash-continued physical lines FIRST and UNCONDITIONALLY,
# because that is what a C++ implementation does in translation phase 2,
# before comments and literals exist. This script's subject is QML, and
# QML/JS HAS NO BACKSLASH-NEWLINE SPLICING OUTSIDE STRING LITERALS: in JS a
# backslash-newline is a LineContinuation, and it is defined only INSIDE a
# string literal. Outside one there is no phase 2 at all -- the two physical
# lines stay two lines to the engine, and ASI (automatic semicolon
# insertion) may even put a statement boundary between them. A pre-pass here
# would therefore JOIN TWO LINES THE ENGINE KEEPS APART. That is WRONG, not
# merely unnecessary: it would move code onto a line the engine never has it
# on, shift every line number this script prints, and let a construct hide by
# being read as part of its predecessor -- the inverse of the fail-open the C
# scanner's pre-pass closes. So the two scanners differ here BY DESIGN, and
# neither may be "made consistent" with the other by copying the pre-pass
# across.
#
# THIS PARAGRAPH IS THE POINT, NOT A FOOTNOTE. An asymmetry nobody wrote
# down is how MIT-QML-12's file-scoped closure survived three cycles; writing
# it here is part of the same change that added the pre-pass next door. It
# records a design decision only -- it closes nothing, and in particular it
# is not evidence about AR-9 or T-Q32, neither of which this comment or that
# change may be read as closing.
#
# The shape that IS this scanner's business -- a QML string literal
# continued onto the next line with a trailing backslash -- stays exactly
# where it was: the MIT-QML-13(h) census below counts it as
# LITERAL-CONTINUATION and FAILS CLOSED on the first instance, because this
# scanner tracks no literal state and such a line would run its // truncation
# past its own end. Failing closed on it is the RIGHT answer here; splicing
# it would not be.
#
# Line-preserving BY CONSTRUCTION: exactly one `print` per input line in
# strip mode, so callers that report or compare LINE NUMBERS (the awk NR
# users, the arm/eval/loadFromCache position checks, the AC-13.48 census)
# stay accurate across a multi-line block comment.
SCAN_QML_AWK='
    function bump(k) { if (mode != "strip") cnt[k] += 1 }
    # The UNHANDLED-SHAPE key set, DECLARED IN THE SCANNER and printed by
    # -v mode=ukeys, so the shell tripwire below derives its counters from the
    # scanner instead of carrying a hand-written copy of them. A hand-written
    # copy is how this scanner came to declare two keys and need four
    # (cycle-9 re-review #2, H-1), and the un-bijective key
    # set in the sibling script is the same defect one file over.
    function ukeys() { return "LITERAL-CONTINUATION REGEX-LITERAL TEMPLATE-LITERAL EXOTIC-LINE-TERMINATOR" }
    BEGIN {
      inblk = 0; blkline = 0
      nk = split("STATE-OUTSIDE STATE-LINE-COMMENT STATE-BLOCK-COMMENT \
EDGE-LINE-COMMENT-WINS-OVER-BLOCK EDGE-BLOCK-WINS-OVER-LINE-COMMENT \
EDGE-BLOCK-CLOSED-SAME-LINE EDGE-BLOCK-CLOSED-LATER-LINE \
EDGE-BLOCK-CODE-BEFORE-OPEN EDGE-BLOCK-CODE-AFTER-CLOSE \
EDGE-BLOCK-CODE-BETWEEN EDGE-BLOCK-UNTERMINATED", kn, " ")
      for (x = 1; x <= nk; x++) cnt[kn[x]] = 0
    }
    {
      line = $0; out = ""; i = 1; n = length(line); closed = 0; between = 0
      while (i <= n) {
        rest = substr(line, i)
        if (inblk) {
          p = index(rest, "*/")
          if (p == 0) { i = n + 1 }
          else {
            inblk = 0; i = i + p + 1; closed = 1
            if (NR == blkline) bump("EDGE-BLOCK-CLOSED-SAME-LINE"); else bump("EDGE-BLOCK-CLOSED-LATER-LINE")
          }
        } else {
          p1 = index(rest, "/*")
          p2 = index(rest, "//")
          if (p2 > 0 && (p1 == 0 || p2 < p1)) {
            bump("STATE-LINE-COMMENT")
            if (p1 > 0) bump("EDGE-LINE-COMMENT-WINS-OVER-BLOCK")
            if (substr(rest, 1, p2 - 1) ~ /[^ \t]/) { bump("STATE-OUTSIDE"); if (closed) { bump("EDGE-BLOCK-CODE-AFTER-CLOSE"); closed = 0; between = 1 } }
            out = out substr(rest, 1, p2 - 1); i = n + 1
          }
          else if (p1 > 0) {
            bump("STATE-BLOCK-COMMENT")
            if (p2 > 0) bump("EDGE-BLOCK-WINS-OVER-LINE-COMMENT")
            if (substr(rest, 1, p1 - 1) ~ /[^ \t]/) {
              bump("STATE-OUTSIDE"); bump("EDGE-BLOCK-CODE-BEFORE-OPEN")
              if (closed) { bump("EDGE-BLOCK-CODE-AFTER-CLOSE"); closed = 0; between = 1 }
              if (between) bump("EDGE-BLOCK-CODE-BETWEEN")
            }
            out = out substr(rest, 1, p1 - 1); inblk = 1; blkline = NR; i = i + p1 + 1
          }
          else {
            if (rest ~ /[^ \t]/) { bump("STATE-OUTSIDE"); if (closed) { bump("EDGE-BLOCK-CODE-AFTER-CLOSE"); closed = 0 } }
            out = out rest; i = n + 1
          }
        }
      }
      if (mode == "strip") { print out }
      else if (mode == "unhandled") {
        spl = 0; k = n
        while (k >= 1 && substr(line, k, 1) == "\\") { spl = 1 - spl; k -= 1 }
        if (spl) printf "%d\tLITERAL-CONTINUATION\t%s\n", FNR, $0
        # TEMPLATE-LITERAL. CYCLE-9 RE-REVIEW #2, H-1, first of two shapes.
        # A backtick surviving into the STRIPPED text is a template literal
        # this scanner has no state for, and its body is read as code: a
        # `/*` or a `//` inside one opens comment state and blanks live code
        # after it. Falsified on the real shipped qml/components/
        # AttributionLabel.qml -- `var s = ` backtick `a /* b` backtick on the
        # line before a console.log() took MIT-LOG-03(f) from exit 1 to
        # exit 0, and that rule has NO python backstop.
        #
        # THE TEST IS ON `out`, NOT ON $0, AND THAT IS THE WHOLE DESIGN. This
        # tree writes markdown-style backticks in COMMENTS throughout (50+
        # lines under qml/, including the two BUG-27 files that may not be
        # touched); testing the raw line would fail every one of them. `out`
        # is what this scanner believes is code, so the question asked is
        # exactly the right one: "is there a backtick in what I am about to
        # hand to a rule?" A backtick inside an ordinary STRING literal fires
        # too -- this scanner tracks no string state either (MIT-QML-13(e)) --
        # and that direction is fail-CLOSED and stays: the answer is to give
        # the scanner the state, never an exception.
        if (index(out, "`") > 0) printf "%d\tTEMPLATE-LITERAL\t%s\n", FNR, $0
        # EXOTIC-LINE-TERMINATOR. H-1, second shape, found by a DIFFERENT
        # reviewer than the first -- neither found the others.
        # ECMAScript has FOUR line terminators and this scanner knows one.
        # LF is awk s record separator, so it is never inside $0; CR,
        # U+2028 (LINE SEPARATOR, bytes e2 80 a8) and U+2029 (PARAGRAPH
        # SEPARATOR, e2 80 a9) are, and the QML engine ENDS A // COMMENT at
        # every one of them while this scanner blanks to the end of the
        # record. `// note<U+2028>console.log("SHIPPED")` therefore runs in
        # the shipped app and was invisible here: exit 1 -> exit 0, qmllint
        # clean. Matched as BYTES so the result does not depend on the
        # locale awk was started in.
        #
        # THE CR LIMB IS NOT DEAD CODE HERE, unlike its namesake in the
        # python scanners: awk reads records at "\n", so a CRLF file leaves
        # the CR inside $0 where this sees it. That asymmetry is stated
        # because the python side s \r really is unreachable under universal
        # newlines and the two must not be assumed to be the same claim.
        if (index($0, "\r") > 0 || index($0, "\342\200\250") > 0 || index($0, "\342\200\251") > 0)
          printf "%d\tEXOTIC-LINE-TERMINATOR\t%s\n", FNR, $0
        # A conservative regular-expression-literal detector. ECMAScript
        # allows /re/ wherever a value may start, and this scanner has no
        # state for one, so a /* or // inside a regex would be read as a
        # comment. The test: a "/" in value position (preceded, ignoring
        # blanks, by one of = ( , : [ ! & | ? { ; or the word return),
        # followed by something that is not / * or a blank, with a later
        # unescaped "/" on the same line.
        t = line
        while (match(t, /(^|[=(,:\[!&|?{;]|[^A-Za-z0-9_]return)[ \t]*\/[^\/*[:space:]]/) > 0) {
          seg = substr(t, RSTART + RLENGTH)
          if (seg ~ /[^\\]\//) { printf "%d\tREGEX-LITERAL\t%s\n", FNR, $0; break }
          t = seg
        }
      }
    }
    END {
      if (inblk) cnt["EDGE-BLOCK-UNTERMINATED"] += 1
      if (mode == "census") for (x = 1; x <= nk; x++) printf "%s\t%d\n", kn[x], cnt[kn[x]]
      if (mode == "ukeys") { uk = split(ukeys(), ukn, " "); for (x = 1; x <= uk; x++) print ukn[x] }
    }'

strip_comments()        { awk -v mode=strip     "$SCAN_QML_AWK" "$1"; }
strip_comments_census() { awk -v mode=census    "$SCAN_QML_AWK" "$1"; }
strip_comments_unhandled() { awk -v mode=unhandled "$SCAN_QML_AWK" "$1"; }
# The scanner's OWN declaration of the shapes it has no state for.
strip_comments_ukeys()  { awk -v mode=ukeys     "$SCAN_QML_AWK" /dev/null; }


# ======================================================================
# GATE INTEGRITY -- MIT-QML-13(b1)(b2), BEFORE ANY RULE RUNS
# ======================================================================
#
# WHY THIS IS HERE AND NOT ONLY IN THE SIBLING (cycle-6 stage-5 re-review,
# GATE-3). THREAT_MODEL §7.11.3 says the conversion runs through TWO shell
# scripts, and MIT-QML-13(b1) says the invariance is asserted "over each
# script's own corpus". Until this block existed, (b1), (b2) and (c) lived
# ENTIRELY in tools/check-security-gates.sh: counted at the moment this block
# was written, 36 references there against 1 here -- while THIS script is the
# one carrying FR-32, MIT-POL-15(d) and the US-14 indicator pins. That is §7.11.3's signature failure recurring: A
# GENERAL PROPERTY DISCHARGED BY THE ONE SCRIPT IN FRONT OF WHOEVER WROTE IT.
# There was no live defect here (strip_comments was already the character
# scanner the sibling was rewritten to copy, and it deletes no line over any
# file in the corpus), but an unasserted property is not a held property --
# which is the whole content of the row.
#
# TWO CLAUSES, IN THIS ORDER, because they answer different questions:
#   (b2) does the stripper still do what it did?   -- a pinned FIXTURE PAIR
#   (b1) does the PROPERTY hold on the real input? -- a measured INVARIANT

# ---- MIT-QML-13(b2): the committed fixture pair ------------------------
#
# THE FIXTURE IS A FILE IN THE REPOSITORY, NOT A HEREDOC, and its output is
# compared BYTE FOR BYTE against a pinned .expected:
#   - a heredoc lives in the same file as the stripper it checks, so one edit
#     moves both and the check still passes; a committed pair shows up in the
#     diff as what it is -- a change to this gate's recorded behaviour;
#   - a hand-written assertion only ever sees the shapes whoever wrote it
#     thought of, and the byte comparison catches the drift nobody predicted
#     (a lost trailing space, two lines joined, a swallowed literal, a shifted
#     line number).
# The NAMED assertions are kept alongside it because they say what the drift
# COSTS -- which rule in this file starts lying -- rather than "output differs
# at byte 214".
#
# THE SHAPE LIST IS DERIVED, NOT ENUMERATED, AND THE DERIVATION IS CHECKED
# RATHER THAN ASSERTED (THREAT_MODEL v1.9.3 §7.12.2). This block used to name
# four shapes (i)-(iv) -- a hand-written closed set, the
# MIT-QML-07(e)/MIT-QML-09(a) failure shape, and the reason the round-2
# re-review found three shapes nobody had thought of. Nothing below
# enumerates a shape. The rule is ONE CASE PER STATE AND PER TRANSITION THE
# SCANNER IMPLEMENTS, enforced by running the scanner over the fixture in
# CENSUS mode: the counters ARE the scanner's states and edges, so a state
# added without a fixture case reads 0 and FAILS BY NAME.
echo "== gate integrity: comment stripper self-test (MIT-QML-13(b2)) =="
sq_f="$root/tools/fixtures/strip_comments.fixture"
sq_e="$sq_f.expected"
sq_fail0="$fail"
sq_bad() { echo "FAIL: gate integrity: strip_comments -- $*"; fail=1; }
if [ ! -f "$sq_f" ] || [ ! -s "$sq_f" ] || [ ! -f "$sq_e" ] || [ ! -s "$sq_e" ]; then
  sq_bad "the MIT-QML-13(b2) fixture pair tools/fixtures/strip_comments.fixture{,.expected} is missing or empty, so the stripper EVERY rule below reads the tree through is UNPINNED -- and it is also the only member of the (b1) corpus carrying a block comment of any kind, so (b1) goes inert with it. That is the T-Q32 state exactly: the gate would report on a file it never saw, in the fail-open direction, and nothing here would say so."
else
  sq_in="$(awk 'END { print NR + 0 }' "$sq_f")"
  # Counted straight off the pipe, never off a variable: command substitution
  # eats trailing newlines, and the never-closed block comment deliberately
  # ends the fixture with blank output lines. Counting the variable would
  # report a shrink the stripper did not cause -- a false FAIL in the one
  # block whose job is to be believed.
  sq_out_n="$(strip_comments "$sq_f" | awk 'END { print NR + 0 }')"
  sq_out="$(strip_comments "$sq_f")"
  # (b2) THE BYTE COMPARISON. First, because it is the general one.
  if ! strip_comments "$sq_f" | cmp -s - "$sq_e"; then
    sq_bad "its output on tools/fixtures/strip_comments.fixture no longer matches the pinned tools/fixtures/strip_comments.fixture.expected BYTE FOR BYTE. Either the stripper changed behaviour or the fixture moved; neither may pass silently, because every rule in this file reads the tree through this function. First differences:"
    diff <(strip_comments "$sq_f") "$sq_e" | head -n 20 | sed 's|^|      |'
  fi
  # (b2) THE DERIVED-FIXTURE CHECK: every state the scanner enters and every
  # transition it takes must be exercised by the fixture. The names come from
  # the scanner's own BEGIN list, so this cannot fall behind it.
  sq_gap="$(strip_comments_census "$sq_f" | awk -F'\t' '$2 == 0 { print $1 }')"
  if [ -n "$sq_gap" ]; then
    sq_bad "the fixture does not exercise every state and transition the scanner implements, so (b2)'s shape list has fallen behind the scanner again -- which is the ENUMERATED-LIST defect §7.12.2 replaced with this derivation. Add one case per name below, with its CORRECT output and never today's:"
    printf '%s\n' "$sq_gap" | sed 's|^|        |'
  fi
  # The named consequences, each a shape a deleting stripper gets wrong.
  if ! printf '%s\n' "$sq_out" | grep -Fq 'property int a: 1'; then
    sq_bad "code on a line whose block comment OPENS there was deleted (the G1 range-delete shape). Every MIT-POL-10 count in this file -- the arm, evaluateCoverage(), loadFromCache() -- would then be satisfied by a mitigation that had been commented out."
  fi
  if ! printf '%s\n' "$sq_out" | grep -Fq 'property int b: 2'; then
    sq_bad "a live statement PRECEDED on its line by a closing '*/' was deleted. The same class read from the other end, and the same fail-open direction."
  fi
  if ! printf '%s\n' "$sq_out" | grep -Fq 'property int c: 3'; then
    sq_bad "a live statement sitting BETWEEN two block comments on one line was deleted. A single span substitution that is not repeated across the line loses it."
  fi
  if ! printf '%s\n' "$sq_out" | grep -Fq 'property int f: 6'; then
    sq_bad "a '/*' appearing AFTER a '//' on the same line opened block-comment state, so everything below it in the file was blanked. The // wins: what follows it is comment, opener included."
  fi
  if ! printf '%s\n' "$sq_out" | grep -Fq 'property int h: 8'; then
    sq_bad "a live statement following a block comment that CONTAINED a '//' was deleted -- the // is inside the block and must not terminate anything."
  fi
  if ! printf '%s\n' "$sq_out" | grep -Fq 'text: qsTr("Fixture indicator")'; then
    sq_bad "the indicator's own text line did not survive stripping. The US-14 / AC-13.15a(2) / AC-13.16a(b) / AC-13.48 clauses read that line out of stripped text; if it can vanish, they check nothing and print the reassuring note."
  fi
  if printf '%s\n' "$sq_out" | grep -Fq 'STRIPPERCANARY'; then
    sq_bad "COMMENT TEXT SURVIVED stripping, the never-closed /* at the end of the fixture included. A comment explaining why an API is forbidden would now trip the rule that forbids it, which is the whole reason this script strips at all."
  fi
  if [ "$sq_out_n" -ne "$sq_in" ]; then
    sq_bad "no longer LINE-PRESERVING on the fixture ($sq_in in, $sq_out_n out). Every caller in this file that compares line numbers taken out of stripped text -- MIT-POL-10's arm/eval/loadFromCache positions, the AC-13.48 census, the MIT-QML-02/-06 awk scanners -- would report the wrong line."
  fi
  # THE RESIDUAL, ASSERTED AS A FACT RATHER THAN DESCRIBED (MIT-QML-13(e)).
  # strip_comments does NOT track string literals, so a // inside one
  # truncates the line there. It is a live, bounded residual -- it can HIDE a
  # match, never invent one -- and it is what makes MIT-QML-05's image-source
  # rule a RAW site (see the (c) enumeration in this script's header). It is
  # pinned so that a future literal-aware rewrite arrives as a visible change
  # to this fixture and not as a silent change to what every rule sees.
  if printf '%s\n' "$sq_out" | grep -Fq 'overpass-api.de'; then
    sq_bad "strip_comments now KEEPS a // inside a string literal. That is an IMPROVEMENT, not a fault -- but it changes what every rule in this file reads, so it must arrive with an updated tools/fixtures/strip_comments.fixture.expected, an updated MIT-QML-13(e) residual, a case added to the scanner's census for the new state, and a re-examination of the RAW sites that exist only because of the truncation (MIT-QML-05's image sources)."
  fi
  unset sq_in sq_out sq_out_n sq_gap
fi
# ---- MIT-QML-13(b2) FOR THE UNHANDLED-SHAPE TRIPWIRE: AN OUTPUT ORACLE --
#
# CYCLE-9 RE-REVIEW #2, H-1. Review laid the three scanners in this tree side
# by side and the column this one was empty in was OUTPUT ORACLE:
#
#     python _es_strip x3   literal states yes   exotic terms yes   oracle YES
#     SCAN_C_AWK            literal states yes   exotic terms yes   oracle none for ES
#     SCAN_QML_AWK          literal states NO    exotic terms NO    oracle NO
#
# The block above is an oracle for this scanner's STRIP mode. Its UNHANDLED
# mode -- the whole fail-closed tripwire, and the only thing standing between
# this script and the two live fail-opens H-1 found -- had none, so a detector
# could be declared and never fire and nothing would say so. That is not a
# hypothetical: LITERAL-CONTINUATION and REGEX-LITERAL sat here for four
# passes with no case anywhere in the tree that made either of them print.
#
# TWO CLAUSES, AND THE SECOND IS THE GENERAL ONE:
#   (1) the output is compared BYTE FOR BYTE against a committed .expected,
#       so a detector that changes what it reports arrives in the diff;
#   (2) EVERY KEY THE SCANNER DECLARES in ukeys() must appear in that output.
#       The list is walked, not written out here, so a key added to the
#       scanner without a fixture case FAILS BY NAME -- the same derivation
#       the census clause above uses, applied to the half that had none.
# The fixture also carries NEGATIVE controls (an even backslash run, a
# division, a backtick inside a comment, a plain comment), whose absence from
# the pinned output is what distinguishes a detector that is right from one
# that says yes to everything.
su_f="$root/tools/fixtures/strip_comments_unhandled.fixture"
su_e="$su_f.expected"
if [ ! -f "$su_f" ] || [ ! -s "$su_f" ] || [ ! -f "$su_e" ] || [ ! -s "$su_e" ]; then
  sq_bad "the MIT-QML-13(b2) unhandled-shape fixture pair tools/fixtures/strip_comments_unhandled.fixture{,.expected} is missing or empty, so the fail-CLOSED tripwire at MIT-QML-13(h) below is UNPINNED: every one of its detectors could be dead and the gate would print a row of reassuring zeros. That is the state this scanner was actually in when two live fail-opens were found in it by hand."
else
  if ! strip_comments_unhandled "$su_f" | cmp -s - "$su_e"; then
    sq_bad "the unhandled-shape detectors no longer match tools/fixtures/strip_comments_unhandled.fixture.expected BYTE FOR BYTE. Either a detector changed what it reports or the fixture moved; neither may pass silently, because these detectors are the only thing that fails closed on a lexical shape this scanner cannot read. First differences:"
    diff <(strip_comments_unhandled "$su_f") "$su_e" | head -n 20 | sed 's|^|      |'
  fi
  su_miss=""
  while IFS= read -r su_k; do
    [ -n "$su_k" ] || continue
    cut -f2 "$su_e" | grep -Fxq "$su_k" || su_miss="$su_miss        $su_k"$'\n'
  done < <(strip_comments_ukeys)
  if [ -n "$su_miss" ]; then
    sq_bad "the fixture does not make the scanner emit every unhandled shape it DECLARES, so a declared detector could be dead and this gate would print it as a zero. Add one case per name below to tools/fixtures/strip_comments_unhandled.fixture (with its CORRECT output, never today's):"
    printf '%s' "$su_miss"
  fi
  unset su_k su_miss
fi
if [ "$fail" -eq "$sq_fail0" ]; then
  echo "  note: strip_comments matches tools/fixtures/strip_comments.fixture.expected byte for byte;"
  echo "        the fixture exercises every state and transition the scanner implements; comment text"
  echo "        does not survive; line count unmoved; the // -inside-a-literal residual is where it was"
  echo "        pinned -- OK"
  echo "  note: and mode=unhandled matches tools/fixtures/strip_comments_unhandled.fixture.expected byte"
  echo "        for byte, with every one of the $(strip_comments_ukeys | grep -c .) shape(s) ukeys() declares emitted by that fixture"
  echo "        and the negative controls beside them silent -- OK"
fi
unset sq_fail0 su_f su_e

# ---- gate integrity: THE THREE COPIES OF THE ECMAScript SCANNER ---------
#
# CYCLE-9 RE-REVIEW. Review's own words about H1: "The three copies are
# byte-identical, so this is one defect in three places, not drift." That was
# TRUE and NOTHING IN THE TREE ASSERTED IT. Three deliberate copies of a
# scanner with no check that they are the same copy is a drift that would
# show up as one block reading the tree differently from the other two --
# and every difference between them is, by construction, invisible to every
# rule, because each rule only ever calls the copy in its own block.
#
# The copies are deliberate: each python block is fed to `python3 -c` on its
# own and cannot import from the others without adding a module to the tree
# that the gate would then have to ship and pin. So the duplication stays and
# the IDENTITY is asserted instead.
#
# THE COUNT IS PINNED AT THREE AND RE-STATED DELIBERATELY. A fourth block
# that needs the scanner must add itself here, which is the point: the FAIL
# names the number it found.
echo "== gate integrity: the three ECMAScript scanner copies (MIT-QML-13(b1)) =="
es_self="$root/tools/check-qml-baseline.sh"
es_rep="$(python3 - "$es_self" <<'ESIDPY'
import hashlib, re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
blocks = re.findall(
    r'(?ms)^RX_KW = frozenset\(\("return".*?^    return _es_strip\(src, False, True\)$', s)
digests = sorted(set(hashlib.md5(b.encode("utf-8")).hexdigest() for b in blocks))
print("%d %d %s" % (len(blocks), len(digests), " ".join(d[:12] for d in digests)))
ESIDPY
)"
es_n="$(printf '%s' "$es_rep" | cut -d' ' -f1)"
es_d="$(printf '%s' "$es_rep" | cut -d' ' -f2)"
if [ "$es_n" != "3" ]; then
  echo "FAIL: gate integrity: this file carries $es_n cop(ies) of the ECMAScript scanner (RX_KW .. _es_strip), not 3."
  echo "      A copy that was deleted, renamed or newly added changes which text a rule reads, and no rule"
  echo "      in this file can see the difference -- each one only ever calls the copy in its own python"
  echo "      block. Re-state the number here deliberately, in the same change."
  fail=1
elif [ "$es_d" != "1" ]; then
  echo "FAIL: gate integrity: the $es_n copies of the ECMAScript scanner have DRIFTED -- $es_d distinct"
  echo "      digests: ${es_rep#* * }"
  echo "      The cycle-9 re-review's H1 was one defect in three identical places; the repair is worth"
  echo "      nothing if a later edit reaches only one of them. Every copy is byte-for-byte the same text."
  fail=1
else
  echo "  note: 3 byte-identical copies of the ECMAScript scanner (${es_rep#* * }) -- OK"
fi
unset es_self es_rep es_n es_d

# ---- MIT-QML-13(b1): line-count invariance PLUS a SHAPE CENSUS ----------
#
# The fixture above pins the stripper against a corpus of cases. This asserts
# the PROPERTY, on the actual input, as one comparison:
#
#       lines(strip_comments(f)) == lines(f)   for every f in the corpus
#
# It is implementation-independent: it does not know or care whether
# strip_comments is awk, sed or a rewrite next cycle.
#
# THE IN-CODE CLAIM THAT USED TO BE HERE IS STRUCK, BY NAME, BECAUSE IT WAS
# FALSE ABOUT THIS CORPUS (THREAT_MODEL v1.9.3 §7.12.1, which ordered the
# sibling script's identical sentence struck and which this script had
# re-committed). It read: "it catches the ENTIRE deletion class because any
# transformation that drops a line fails it by construction." It does not. It
# catches a transformation that drops a line OF A SHAPE THIS CORPUS CONTAINS
# -- which is why the fixture is part of the corpus and why the census below
# refuses to let any shape count reach zero.
#
# WHICH CORPUS. Every .qml under qml/ (the `find` loops, and every named-path
# rule -- each of those paths is a member of that set), ONE non-QML file,
# src/search/SearchController.cpp, which the MIT-POL-10 / AC-11.46(3) block
# strips to read followDevice()'s body, AND the (b2) fixture, which this
# script strips too. Stated as the SHELL half's corpus and nothing wider: the
# two python blocks further down carry their own blank_comments()/
# blank_strings() pair over their OWN corpora, which are not this one, and
# each asserts its own invariance and its own census where it stands.
#
# THE NON-VACUITY GUARD IS A SHAPE CENSUS, NEVER A FILE COUNT. A ">= N files"
# guard measures VOLUME; this property needs DISCRIMINATION -- does this
# corpus contain the shape? The guard that used to sit here was `b1_n < 20`,
# printed beside a note reporting a block-comment count that was computed,
# printed, and never acted on. MEASURED 2026-09-16: over qml/ plus
# src/search/SearchController.cpp, NINE OF THE ELEVEN COUNTERS READ ZERO --
# every one that involves a block comment -- and the only two that move are
# STATE-LINE-COMMENT and STATE-OUTSIDE. Not merely "no multi-line block
# comment": no block comment AT ALL. So a line-DELETING stripper shrinks none
# of the shipped corpus and this clause could not fail on the defect it
# exists for.
# The census below counts, over the corpus it has JUST MEASURED, every state
# the scanner enters and every transition it takes, and FAILS naming any that
# reads zero. The count comes from the corpus, so a fixture that is emptied,
# renamed or dropped from the loop fails HERE rather than passing quietly.
#
# Lines are counted as awk RECORDS, not as newline bytes, so a file with no
# final newline is not reported as a one-line growth it does not have.
echo "== gate integrity: strip line-count invariance + shape census (MIT-QML-13(b1)) =="
b1_corpus() { find "$qml" -name '*.qml' | sort
              echo "$root/src/search/SearchController.cpp"
              echo "$sq_f"; }

# ---- THE FIXTURE THAT MUST BE IN NO CORPUS, ASSERTED ---------------------
#
# Stage 4 escalated this at the end of the sixth pass and asked whether
# "tools/fixtures/strip_comments_unhandled.fixture is deliberately in NO
# corpus" was the right call. It is, and the reason has to be a rule rather
# than a sentence in the fixture's header: that file carries, ON PURPOSE, the
# exact lexical shapes the fail-CLOSED tripwire at MIT-QML-13(h) refuses. A
# corpus member carrying them would make this gate red on its own test data --
# the instrument failing because of the fixture that proves the instrument
# works -- and the failure would name a RULE, not the fixture.
#
# What was missing was not the decision but the guard on it. ONE WORD widening
# a corpus is exactly this cycle's H-3 (`-o -name '*.mjs'`), and one word here
# -- an extension list growing "fixture", a find expression reaching into
# tools/fixtures/ -- pulls this file in. Asserted, so that discovery is
# immediate and named instead of confusing.
su_excl="$root/tools/fixtures/strip_comments_unhandled.fixture"
su_in=""
while IFS= read -r su_c; do
  [ "$su_c" = "$su_excl" ] && su_in="$su_in        ${su_c#$root/}"$'\n'
done < <(b1_corpus)
if [ -n "$su_in" ]; then
  sq_bad "tools/fixtures/strip_comments_unhandled.fixture is IN this script's scanning corpus, and it must not be. It is the output oracle for mode=unhandled and it carries the shapes that tripwire fails CLOSED on; a corpus that reads it makes this gate red on its own test data. A fixture a tripwire must refuse cannot also be a file the tripwire reads. If a corpus was just widened by one word, that word is what to look at:"
  printf '%s' "$su_in"
fi
unset su_excl su_c su_in
b1_n=0
b1_bad=""
while IFS= read -r b1_f; do
  [ -n "$b1_f" ] || continue
  [ -f "$b1_f" ] || continue
  b1_n=$((b1_n + 1))
  b1_in="$(awk 'END { print NR + 0 }' "$b1_f")"
  b1_out="$(strip_comments "$b1_f" | awk 'END { print NR + 0 }')"
  if [ "$b1_in" -ne "$b1_out" ]; then
    b1_bad="strip_comments: ${b1_f#$root/} -- $b1_in line(s) in, $b1_out line(s) out"
    break
  fi
done < <(b1_corpus)
b1_cen="$(while IFS= read -r b1_f; do
            [ -f "$b1_f" ] && strip_comments_census "$b1_f"
          done < <(b1_corpus) \
          | awk -F'\t' '{ c[$1] += $2 } END { for (k in c) printf "%s\t%d\n", k, c[k] }' | sort)"
b1_zero="$(printf '%s\n' "$b1_cen" | awk -F'\t' '$2 == 0 { print $1 }')"
b1_shapes="$(printf '%s\n' "$b1_cen" | grep -c . || true)"
if [ -n "$b1_bad" ]; then
  echo "FAIL: MIT-QML-13(b1): strip_comments is NOT LINE-PRESERVING on a file in its corpus -- $b1_bad."
  echo "      It may blank a line; it may never delete one, and it may never remove a character that is code."
  echo "      A transformation that shrinks the corpus can only LOWER counts and SATISFY absences, and almost"
  echo "      every rule below is a count or an absence -- so this defect has no false-FAIL direction and"
  echo "      nothing else in this script would ever surface it (T-Q32). Refusing to run the rules on that basis."
  fail=1
elif [ "$b1_shapes" -eq 0 ]; then
  echo "FAIL: MIT-QML-13(b1): the shape census produced NO counters at all, so the invariance above was"
  echo "      measured but its non-vacuity was not. Fail closed."
  fail=1
elif [ -n "$b1_zero" ]; then
  echo "FAIL: MIT-QML-13(b1): the corpus just measured contains NO INSTANCE of the shape(s) below, so the"
  echo "      invariance held over a corpus that cannot exhibit its own failure -- which is not a measurement"
  echo "      (THREAT_MODEL v1.9.3 §7.12.1). Restore tools/fixtures/strip_comments.fixture to the corpus, or"
  echo "      add a case for a shape the scanner has newly learned:"
  printf '%s\n' "$b1_zero" | sed 's|^|        |'
  fail=1
else
  echo "  note: lines(strip_comments(f)) == lines(f) holds over all $b1_n file(s) in this gate's shell corpus"
  echo "        (qml/**/*.qml + src/search/SearchController.cpp + the (b2) fixture), and that corpus contains"
  echo "        at least one instance of each of the $b1_shapes states and transitions the scanner implements -- OK"
fi

# ---- MIT-QML-13(h): THE CENSUS TRIPWIRE ---------------------------------
#
# A shape the scanner has NO STATE for may not enter the corpus unnoticed.
# Counted on every run, over the same corpus (b1) just measured; any non-zero
# count is a FAIL naming file, line and shape. IT IS A TRIPWIRE, NOT A
# PROHIBITION: the correct response when it fires is TO GIVE THE SCANNER THE
# STATE, not to delete the line and not to annotate around it. THERE IS NO
# EXCEPTIONS LIST AND THERE MAY NOT BE ONE (MIT-QML-08(h1): a gate whose
# exception list is unchecked will grow one). The counts print with their
# values on success, so a census that has silently stopped counting is
# visible. The detector is the SAME PROGRAM as strip_comments
# (-v mode=unhandled), so it cannot disagree with it about where a comment
# begins.
#
#   LITERAL-CONTINUATION  a line ending in an odd number of backslashes.
#                         ECMAScript continues a string literal across such a
#                         newline; this scanner has no continuation state of
#                         any kind, so the next line would be read as code
#                         and truncated at a // that is inside the literal
#                         (THREAT_MODEL §7.12.2 shape (vi)).
#   REGEX-LITERAL         a /re/ literal. ECMAScript allows one wherever a
#                         value may start and this scanner has no state for
#                         it, so a /* inside one would open block-comment
#                         state and blank the rest of the file.
#   TEMPLATE-LITERAL      a backtick in the STRIPPED text. Same hazard as the
#                         line above, by a different literal form; added
#                         cycle-9 re-review #2 (H-1) after a template literal
#                         carrying a /* took MIT-LOG-03(f) from exit 1 to
#                         exit 0 on a real shipped .qml.
#   EXOTIC-LINE-TERMINATOR
#                         a CR, U+2028 or U+2029. ECMAScript has four line
#                         terminators and this scanner knows one, so a //
#                         comment the ENGINE ends at one of the other three
#                         is blanked here to the end of the record, taking
#                         live code with it. Same H-1, found by a different
#                         reviewer.
#
# THE KEY LIST ABOVE IS PROSE; THE ENFORCED ONE IS THE SCANNER'S. The four
# names come out of SCAN_QML_AWK's own ukeys() via strip_comments_ukeys(),
# and this block checks the correspondence in BOTH directions -- a hit
# carrying an undeclared key FAILS here, and a declared key the scanner never
# emits FAILS in the (b2) oracle below. Two keys hand-copied into a shell
# `case` is what H-1 was: the scanner needed four and the shell listed two,
# so the two missing shapes fell through the `case` and were counted by
# nothing.
#
# WHAT IS DELIBERATELY NOT COUNTED HERE, so it is not mistaken for an
# oversight: the PLAIN string-literal class -- a // or /* inside an ordinary
# one-line literal. That is MIT-QML-13(e)'s recorded residual, it is live
# rather than latent, it is pinned as behaviour in the .expected, and it is
# measured as a number on every run by tools/check-security-gates.sh. (h)'s
# subject is the LATENT shapes; (e) is not folded into it and is not
# discharged by it.
echo "== gate integrity: shapes the scanner has no state for, counted (MIT-QML-13(h)) =="
h_hits=""
h_files=0
h_undecl=""
h_keys="$(strip_comments_ukeys)"
h_nkeys="$(printf '%s\n' "$h_keys" | grep -c . || true)"
declare -A h_cnt=()
while IFS= read -r h_k; do [ -n "$h_k" ] && h_cnt["$h_k"]=0; done <<< "$h_keys"
while IFS= read -r h_f; do
  [ -f "$h_f" ] || continue
  h_files=$((h_files + 1))
  while IFS= read -r h_line; do
    [ -n "$h_line" ] || continue
    # field 2 of the scanner's own `LINE<TAB>KEY<TAB>TEXT`, so the counter is
    # keyed by what the scanner PRINTED and a name this block does not know
    # cannot be silently dropped on the floor.
    h_k="$(printf '%s' "$h_line" | cut -f2)"
    if [ -n "${h_cnt[$h_k]+x}" ]; then h_cnt["$h_k"]=$(( ${h_cnt[$h_k]} + 1 ))
    else h_undecl="$h_undecl$h_k"$'\n'; fi
    h_hits="$h_hits${h_f#$root/}:$h_line"$'\n'
  done < <(strip_comments_unhandled "$h_f")
done < <(b1_corpus)
if [ "$h_nkeys" -eq 0 ]; then
  echo "FAIL: MIT-QML-13(h): SCAN_QML_AWK declares NO unhandled-shape keys, so this tripwire is measuring"
  echo "      nothing. The key set is the scanner's ukeys(); an empty one is a tripwire that has been"
  echo "      disconnected rather than one that found nothing."
  fail=1
elif [ -n "$h_undecl" ]; then
  echo "FAIL: MIT-QML-13(h): the scanner emitted unhandled-shape key(s) it does not DECLARE in ukeys():"
  printf '%s' "$h_undecl" | sort -u | sed 's|^|        |'
  echo "      A printed key that the declaration does not carry is a shape the census cannot count, which"
  echo "      is how H-1's two shapes fell through a hand-written shell 'case' for four runs. Declare it."
  fail=1
fi
if [ "$h_files" -eq 0 ]; then
  echo "FAIL: MIT-QML-13(h): the census examined ZERO files, so the counts below are not measurements."
  echo "      A census that has silently stopped counting must fail, not print zeros."
  fail=1
elif [ -n "$h_hits" ]; then
  echo "FAIL: MIT-QML-13(h): this gate's corpus contains a lexical shape strip_comments has NO STATE for, so"
  echo "      what the gate reads is not what the QML engine reads. Give the scanner the state -- do not"
  echo "      delete the line and do not add an exception (an exceptions list for this clause is forbidden):"
  printf '%s' "$h_hits" | sed 's|^|        |'
  fail=1
else
  h_row=""
  while IFS= read -r h_k; do
    [ -n "$h_k" ] || continue
    h_row="$h_row$h_k ${h_cnt[$h_k]}, "
  done <<< "$h_keys"
  echo "  note: MIT-QML-13(h): over $h_files file(s) in this gate's shell corpus, all $h_nkeys shape(s) the"
  echo "        scanner declares it has no state for -- ${h_row%, }. Every name and every number comes from"
  echo "        SCAN_QML_AWK's own ukeys() on this run, so a census that has stopped counting shows as a"
  echo "        zero FILE count and fails above, and a key the shell does not know fails above too -- OK"
fi
unset b1_f b1_in b1_out h_f h_line h_hits h_files h_k h_row h_undecl
unset h_cnt h_keys h_nkeys

hits_in_qml() {
  # $1 = fixed string to look for, searched in comment-stripped sources
  local needle="$1"
  local f
  while IFS= read -r f; do
    if strip_comments "$f" | grep -Fn -- "$needle" >/dev/null; then
      strip_comments "$f" | grep -Fn -- "$needle" | sed "s|^|${f#$root/}:|"
    fi
  done < <(find "$qml" -name '*.qml')
}

report() {
  # $1 = needle, $2 = explanation
  local h
  h="$(hits_in_qml "$1")"
  if [ -n "$h" ]; then
    echo "FAIL: '$1' -- $2"
    echo "$h"
    fail=1
  fi
}

# ---- post-QtQuick-2.0 API (device Qt is 5.6) -------------------------
echo "== QtQuick 2.0 baseline =="
report 'mipmap'             'Image.mipmap requires QtQuick 2.3'
report 'autoTransform'      'requires QtQuick 2.5'
report 'sourceClipRect'     'requires QtQuick 2.15'
report 'reuseItems'         'requires QtQuick 2.15'
report 'containmentMask'    'requires QtQuick 2.11'
report 'renderTypeQuality'  'requires QtQuick 2.15'
report 'textureMirroring'   'requires QtQuick 2.6'
report 'currentFrame'       'requires QtQuick 2.14'
report 'frameCount'         'requires QtQuick 2.14'
report 'restoreMode'        'requires QtQuick 2.14'
report 'TapHandler'         'input handlers require QtQuick 2.12'
report 'PointHandler'       'input handlers require QtQuick 2.12'
report 'HoverHandler'       'input handlers require QtQuick 2.12'
report 'DragHandler'        'input handlers require QtQuick 2.12'
report 'PinchHandler'       'input handlers require QtQuick 2.12'
report 'WheelHandler'       'input handlers require QtQuick 2.14'
report 'required property'  'requires QtQuick 2.15'
report 'Qt.callLater'       'requires Qt 5.8'
report 'Qt.labs'            'Qt.labs modules are not on the Harbour allowed list'
report 'QtQuick.Layouts'    'not on the Harbour allowed list for this baseline'
report 'setLineDash'        'Canvas dash API requires Qt 5.12'
report 'getLineDash'        'Canvas dash API requires Qt 5.12'
report 'lineDashOffset'     'Canvas dash API requires Qt 5.12'
report 'ellipse('           'Canvas ellipse() requires Qt 5.11'

# Every QML file must import exactly QtQuick 2.0.
#
# MIT-QML-13(c) RAW SITE, chosen: both patterns are anchored at column 0,
# which a '//' comment line cannot produce, so there is nothing for a
# stripper to protect here. (A block comment carrying a bare import at
# column 0 would still match -- fail-CLOSED, and it has never occurred.)
while IFS= read -r f; do
  if ! grep -q '^import QtQuick 2\.0$' "$f"; then
    echo "FAIL: ${f#$root/} does not import QtQuick 2.0"
    fail=1
  fi
  bad=$(grep -n '^import QtQuick 2\.\([1-9]\|[0-9][0-9]\)' "$f")
  if [ -n "$bad" ]; then
    echo "FAIL: ${f#$root/} imports a QtQuick newer than 2.0"
    echo "$bad"
    fail=1
  fi
done < <(find "$qml" -name '*.qml')

# ======================================================================
# FR-27 / ADR-017 QML resolvability  (cycle 5, AC-12.5, AC-12.5a, AC-12.5b,
# AC-12.6, AC-12.7; OQ-16 answered in ARCHITECTURE §18.2)
# ======================================================================
#
# WHY THIS EXISTS. Cycle 4 shipped `qml/cover/CoverPage.qml` instantiating
# `FactBadge` four times with no `import "../components"`. An unresolvable
# type is a component-creation ERROR, not a warning: the engine aborts
# creation of the WHOLE document, the root CoverBackground never exists, and
# Lipstick is left with an invisible-but-tappable cover (BUG-08). Four gates
# should have caught it and none could, because every one of them measured
# whether the right CHARACTERS were in the file and none measured whether
# the file RESOLVES. qmllint is clean over all of qml/ because Qt 5's
# qmllint is a parser, not a type resolver.
#
# ---------------------------------------------------------------------
# WHAT THIS GATE DOES NOT VERIFY  (AC-12.5b -- verbatim, and it must stay
# verbatim; a stubbed-Silica smoke-load must never be mistaken for device
# parity, and neither must this):
#
#   This gate verifies that every type a shipped QML file instantiates has a
#   provider reachable from that file's imports, against the device's own
#   QtQuick 5.6 and Sailfish.Silica type lists, and that every
#   `Qt.resolvedUrl("….qml")` names a file that exists. It does NOT verify:
#   that a property, signal or enum value exists on any type (a misspelled
#   `onFooChanged` in a `Connections` block, or `Image.mipmap` — the latter is
#   the QtQuick 2.0 baseline section's job, and only for the constructs it
#   lists); that a binding evaluates without a JS error; that a file
#   *creates* successfully on the device (component-creation errors other
#   than an unresolvable type); that Silica paints anything; or that the
#   `harbour.sailtoilet 1.0` singletons expose the members a file reads (that
#   is `tests/qmlsurface/` plus the per-suite metaobject pins). It is not a
#   device-parity check and must not be described as one. The two host
#   engine-load suites (`tst_positiondemand`, `tst_bannernotes`) cover
#   creation for the two Silica-free components only.
#
# AND (MIT-QML-09(d)) -- NOT A SUBSTITUTE FOR THE C++ CONTROLS. This gate
# and its MIT-QML-09 clauses protect DETECTION. What protects the device is
# MIT-POS-01 (PositionService::reconcile()'s applicationState == Active
# conjunct), the foreground network gate (TileLoader.cpp requestFetch()'s
# networkAllowed() check) and ClockService's own stop when the app is not
# Qt::ApplicationActive.
# ---------------------------------------------------------------------
#
# PROVIDER LISTS ARE DERIVED FROM THE SDK TARGET SYSROOT -- the DEVICE's own
# QtQuick.2/QtQml/Sailfish.Silica qmltypes+qmldir, never the host Qt 5.15's
# and never a hand-maintained list. A Silica or QtQuick type that does not
# exist on the target therefore fails HERE, which a stubbed host engine
# could never tell us. That is also why this gate FAILS, and does not SKIP,
# when the sysroot metadata is absent: the asymmetry with
# check-qt56-syntax.sh's SKIP is deliberate (ARCHITECTURE §18.2.1, and the
# orchestrator's stage-2 ruling "a gate that silently passes when it cannot
# see anything is the exact failure AC-12.5a(4) was written against").
echo "== FR-27 / ADR-017 QML resolvability =="

SDK_QML="${SDK_QML:-$HOME/SailfishOS/mersdk/targets/SailfishOS-5.1.0.11-aarch64.default/usr/lib64/qt5/qml}"

# (5) EXCEPTIONS, each of which must carry a REASON.
# One per line: file|type-or-url|reason  (paths relative to the repo root).
# EMPTY TODAY. This block exists so that the next person has a place to put
# a justified exception rather than a reason to weaken the regex; an entry
# whose reason field is empty is itself a FAIL.
fr27_exceptions="$(cat <<'FR27EXC'
FR27EXC
)"

fr27_edges="$(mktemp)"
trap 'rm -f "$fr27_edges"' EXIT

fr27_py="$(cat <<'FR27PY'
import os, re, sys

root     = sys.argv[1]
edge_out = sys.argv[2]
sdk_qml  = sys.argv[3]
exc_text = sys.argv[4]

qml_dir  = os.path.join(root, "qml")
appgraph = os.path.join(root, "src", "app", "AppGraph.cpp")
# MIT-QML-13(b1): the (b2) fixture is a member of THIS block's invariance
# corpus too, and of nothing else here -- it is never scanned by a rule.
fixture_qml = os.path.join(root, "tools", "fixtures", "strip_comments.fixture")
# MIT-QML-13(b1)(b2), cycle 9: the ECMAScript-literal half of this scanner's
# shape list. A SECOND file because strip_comments.fixture is one half of a
# BYTE-FOR-BYTE pinned pair for the SHELL scanner, which implements none of
# these states; putting the cases there would move pinned bytes without
# changing anything the shell scanner does. Read by the python (b1) loops and
# -- since the cycle-9 re-review's M4 -- by the (b2) OUTPUT ORACLE in the
# FR-27 block, which pins both stripper outputs AND the census counts against
# strip_js.fixture.expected. No RULE scans it.
fixture_js = os.path.join(root, "tools", "fixtures", "strip_js.fixture")
# THE SECOND ECMAScript FIXTURE, and the reason there are two is mechanical:
# a "runs to END OF FILE" case ENDS ITS FILE. strip_js.fixture ends with an
# unterminated TEMPLATE literal, which consumes everything after it, so the
# unterminated STRING case cannot also live there -- whichever came second
# would sit inside the first and never be reached. Two to-EOF states, two
# files, both in every corpus and both pinned.
fixture_js_eof = os.path.join(root, "tools", "fixtures", "strip_js_eof.fixture")

findings = []
def fail(msg):
    findings.append(msg)

def rel(p):
    return os.path.relpath(p, root)

def emit_and_exit():
    for m in findings:
        print("FAIL: " + m)
    sys.exit(1 if findings else 0)

# ---- (5) exceptions, each with a REASON ---------------------------------
exceptions = set()
for raw in exc_text.splitlines():
    line = raw.strip()
    if not line or line.startswith("#"):
        continue
    parts = line.split("|")
    if len(parts) != 3:
        fail("FR-27 exception malformed (want file|type-or-url|reason): %s" % line)
        continue
    f, what, why = (p.strip() for p in parts)
    if not why:
        fail("FR-27 exception for %s / %s carries no reason; an exception without a reason is a FAIL" % (f, what))
        continue
    exceptions.add((f, what))

# ---- source scanning helpers -------------------------------------------
# MIT-QML-13(b1)(b2), cycle-6 round 3. The states and transitions
# blank_comments() implements, declared beside it so the census below cannot
# fall behind the loop in EITHER direction: a name the loop bumps that is not
# here FAILS, and a name here the corpus never exercises FAILS. blank_strings()
# implements a strict SUBSET of these states -- outside, and the two literal
# forms -- so one census covers both.
PY_SHAPES = ("STATE-OUTSIDE", "STATE-STRING-DOUBLE", "STATE-STRING-SINGLE",
             "STATE-LINE-COMMENT", "STATE-BLOCK-COMMENT",
             "EDGE-STRING-ESCAPE", "EDGE-STRING-CLOSED",
             "EDGE-STRING-SPANS-LINES", "EDGE-STRING-UNTERMINATED-AT-EOF",
             "EDGE-COMMENT-EXOTIC-TERMINATOR",
             "EDGE-COMMENT-MARKER-INSIDE-STRING",
             "EDGE-BLOCK-SPANS-LINES", "EDGE-BLOCK-UNTERMINATED",
             "STATE-REGEX-LITERAL", "STATE-TEMPLATE-LITERAL",
             "EDGE-REGEX-CHAR-CLASS", "EDGE-REGEX-NEWLINE-ABORTED",
             # cycle-9 RE-REVIEW, H1. The regex-vs-division decision is now
             # a set of NAMED BRANCHES and each of them is a transition, so
             # each is counted and each must have a fixture case. The two
             # DIVISION names are here for the same reason the REGEX ones
             # are: H1 was open in BOTH directions, and a census that only
             # watches the reading it got wrong last time is the same
             # enumerated-list defect one cycle later.
             "EDGE-REGEX-AFTER-CONTROL-PAREN",
             "EDGE-DIVISION-AFTER-CALL-PAREN",
             "EDGE-DIVISION-AFTER-INCREMENT",
             "EDGE-TEMPLATE-INTERPOLATION",
             "EDGE-TEMPLATE-UNTERMINATED")

# ---- ECMAScript LITERAL FORMS THAT ARE NEITHER CODE NOR COMMENT ---------
#
# MIT-QML-13(b1), cycle 9, T-Q32/T-Q33 class. Two literal forms below are
# copied VERBATIM rather than blanked, and the direction is deliberate: every
# caller of these two functions is a PROHIBITION rule, so leaving text visible
# errs CLOSED (a token that is really there is still read) while blanking it
# errs OPEN. A '/' that is really a division and is misread as a regex
# therefore costs a few characters that are not blanked; the converse mistake
# -- the one this script shipped until cycle 9 -- hid whole lines:
#   `s.replace(/[//]/g, "") ; root.preventStealing = true`
# read the '//' inside the character class as a line comment and blanked the
# assignment after it. The same defect ran in the DERIVATION direction as
# well, one character wide: a regex holding a quote (`/"/g`) opened string
# state and swallowed the rest of the line of a SYSROOT file, which can move a
# handler in or out of limb (vi)'s reacting set.
RX_KW = frozenset(("return", "typeof", "instanceof", "in", "new",
                   "delete", "void", "throw", "case", "do", "else",
                   "yield", "await"))

# `of` IS NOT IN THAT SET, and its absence is deliberate. Every other word
# above is a RESERVED word and cannot be an identifier; `of` is CONTEXTUAL,
# so `var of = 4; var q = of / 2, s = "a/b"` is legal code in which the '/'
# is a DIVISION -- and reading it as a regex swallowed the quote and blanked
# the rest of the line (cycle-9 adversarial pass). The only place `of` is an
# operator is a for-of head, where the regex position is after the ')' and is
# decided by the paren rule below.

# THE WORDS THAT MAKE A `( ... )` GROUP A CONTROL-FLOW HEAD rather than a
# call or a parenthesised expression. This set is the whole content of the
# cycle-9 RE-REVIEW's H1: the previous form returned "division" for EVERY
# ')', and `if (t) /[//]/.test(t)` is a REGEX, so scan_regex was never
# called, the '//' inside the character class was read as a line comment,
# and `root.preventStealing = true` after it was blanked -- limb (vi)
# counted 0 on a REAL SHIPPED FILE and the gate exited 0. ECMAScript settles
# this by looking at what the MATCHING '(' belongs to, which is what the
# paren stack below carries.
RX_PAREN_KW = frozenset(("if", "for", "while", "with", "switch", "catch"))

# THE FOUR ECMAScript LINE TERMINATORS. A '//' comment ends at EVERY one of
# them and a regex literal may cross NONE of them. A scanner that knows only
# LF blanks code the engine EXECUTES: `var a = 1 // c<U+2028>root.preventStealing
# = true` runs the assignment, and both scanners in this project hid it until
# the cycle-9 adversarial pass. Verified against the engine, not assumed --
# qmllint ends the comment at CR, LS and PS and parses what follows as code.
LINE_TERM = "\n\r\u2028\u2029"   # LF, CR, LINE SEPARATOR, PARAGRAPH SEPARATOR
# THE \r LIMB IS UNREACHABLE HERE AND IS KEPT AS A GUARD, NOT AS A CLAIM.
# Cycle-9 re-review #2, a Low, and it is worth the four lines because the
# sentence it corrects -- "all four ECMAScript line terminators" -- is the
# kind that stops a reader checking. read() opens in TEXT MODE, so python
# universal-newline translation has already turned every CR and CRLF into a
# LF before this set is consulted; no character in `src` is ever "\r". The
# BEHAVIOUR is nonetheless correct, and correct for that same reason rather
# than by accident of this set: the translation maps a CR onto the LF this
# scanner does handle, so a comment the engine ends at a CR is ended here
# too. The limb stays so that opening in binary or with newline="" cannot
# silently make the file WRONG, and this note stays so that nobody reads it
# as evidence that the CR path is exercised -- it is not, by any corpus.
# The sibling awk scanner in tools/check-security-gates.sh reads RECORDS at
# "\n" and therefore DOES see a CR inside $0; its limb is live. The two
# claims are different and must not be quoted as one.
WS = " \t" + LINE_TERM

# The marker left in prev_ch by a COMPLETED VALUE -- a string, a regex or a
# template literal. It is deliberately NOT ')': ')' now consults the paren
# stack, and a value is not a parenthesis. `"a" / 2` is a division and
# `f(a) / 2` is a division, but they are division for DIFFERENT REASONS and
# spelling them the same character is how the stack would be read stale.
VALUE_END = "\x00"


# ---- THE RESIDUAL OF THIS SCANNER, MEASURED AND NAMED --------------------
#
# Stated here rather than left to be discovered, because an unmeasured premise
# about a stripper is what cost this project H1, then H2, then three more
# fail-opens in an adversarial pass.
#
# (r1) THE '}' BRANCH IS A CONVENTION, NOT A DERIVATION. Distinguishing a
#      block-closing '}' from an object-literal-closing one needs a parser.
#      The convention (block, so a regex may start) is what every ECMAScript
#      lexer uses. The shape it gets wrong is `var o = {a:1} / 2, s = "x/y"`
#      -- arithmetic on an object literal, which is not valid arithmetic --
#      and there the misread regex swallows one quote. Zero instances in any
#      corpus this gate reads.
#
# (r2) WHAT USED TO STAND HERE WAS FALSE AND IS STRUCK. It read: "a string
#      literal that does not close on its line is terminated at the newline,
#      so the lines after it are read as CODE ... THE DIRECTION IS CLOSED --
#      shader text is read as code, so a rule can only ever match MORE, never
#      less." IT IS FAIL-OPEN. QML accepts a multi-line string literal; when
#      the body a newline-terminated reading re-exposes as "code" contains an
#      unterminated `/*`, comment state opens on text that is really string
#      content and the comment then swallows the REAL code after the literal
#      closes -- straight through a prohibited token, on a file qmllint
#      accepts. Both gates exited 0 on an injected `new XMLHttpRequest()`.
#      The reading is now the engine's: a string literal MAY span lines, and
#      a quote that closes NOWHERE in the file is not a literal at all (that
#      is a typo, and letting it run to end of file would blind everything
#      after it). Both directions are counted -- EDGE-STRING-SPANS-LINES and
#      EDGE-STRING-UNTERMINATED-AT-EOF -- so neither is a premise again.


def rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
    """True when a '/' here OPENS a regex literal rather than being the
    division operator. Decided from the last significant token, which is the
    only thing that distinguishes them in ECMAScript.

    EVERY BRANCH IS NAMED, because both error directions are fail-OPEN and
    the cycle-9 re-review demonstrated both:
      - a regex misread as a division lets the '//' inside `/[//]/` open
        line-comment state and blanks the rest of the line (H1, direction A);
      - a division misread as a regex swallows an odd number of quotes,
        inverts string parity, and blank_strings then blanks the rest of the
        line (H1, direction B). "Literals are copied verbatim, so a misread
        division leaves text visible" was the claim this refutes: the text of
        the LITERAL is visible, the text AFTER it is not.
    """
    if prev_ch is None:
        return True                       # start of file: a value may start
    if prev_ch == VALUE_END:
        return False                      # `"a" / 2`, `/re/ / 2`
    if prev_ch == ')':
        # `if (t) /re/` REGEX; `f(a) / 2` DIVISION. paren_word is the word
        # that was in front of the '(' this ')' closed. When there is NO such
        # record -- the stack underflowed -- the answer is UNKNOWN, and an
        # unknown must not license blanking: read it as a regex, which is
        # copied verbatim and hides nothing.
        return paren_word is None or paren_word in RX_PAREN_KW
    if prev_ch == ']':
        return False                      # `a[0] / 2`, `[1,2] / 2`
    if prev_ch == '}':
        # A '}' ends a BLOCK far more often than an object literal, and a
        # statement may begin with a regex. This is the one branch that is a
        # convention rather than a derivation; see (r1) above.
        return True
    if prev_ch in "+-" and doubled:
        return False                      # `i++ / 2`, `i-- / 2`
    if prev_ch.isalnum() or prev_ch in "_$":
        # A WORD REACHED THROUGH '.' IS A PROPERTY NAME, NEVER AN OPERATOR.
        # `o.in / 2`, `o.return / 2`, `o.new / 2` are divisions on a member;
        # without this clause the keyword set claimed them and blank_strings
        # blanked the rest of the line (cycle-9 adversarial pass).
        return (not after_dot) and prev_word in RX_KW
    return True                           # after an operator or a separator


def scan_regex(src, i):
    """src[i] is '/'. -> (index past the literal AND its flags, whether a '/'
    appeared inside a [...] class), or (None, False) when it does not close on
    its own line. A regex literal cannot cross a LINE TERMINATOR -- any of the
    four -- so the terminator is the ABORT condition and the '/' is re-read as
    an ordinary character: a misread division can never run away to end of
    file."""
    j, n = i + 1, len(src)
    cls = cls_slash = False
    while j < n:
        ch = src[j]
        if ch in LINE_TERM:
            return (None, False)
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if cls:
            if ch == '/':
                cls_slash = True
            elif ch == ']':
                cls = False
            j += 1
            continue
        if ch == '[':
            cls = True
            j += 1
            continue
        if ch == '/':
            j += 1
            while j < n and src[j].isalpha():
                j += 1
            return (j, cls_slash)
        j += 1
    return (None, False)


def scan_string(src, i):
    """src[i] opens a string literal. -> the index PAST the closing quote, or
    None when that quote closes NOWHERE in the file.

    IT MAY CROSS LINE TERMINATORS, because QML's engine accepts that and
    Silica's own GLSL `vertexShader: "..."` blocks are written that way. See
    (r2) above for what the newline-terminated reading cost."""
    q = src[i]
    n = len(src)
    j = i + 1
    while j < n:
        if src[j] == '\\' and j + 1 < n:
            j += 2
            continue
        if src[j] == q:
            return j + 1
        j += 1
    return None


def scan_template(src, i, b=None):
    """src[i] is '`'. -> the index PAST the closing backtick, or len(src)
    when the literal is never closed.

    `${ ... }` IS AN INTERPOLATED EXPRESSION, NOT LITERAL TEXT: its braces
    are matched, and a quote, a '//' or a nested template inside one does not
    end the literal. Taking the first backtick after the opener as the closer
    -- what this scanner did until the cycle-9 re-review -- ends the literal
    in the MIDDLE of `a${ f("`") }b`, leaves a stray quote behind it, and
    blank_strings blanks the rest of the line, token and all.

    An unclosed template runs to end of file, and THAT direction is safe:
    template text is copied VERBATIM, so it hides nothing from a prohibition
    rule. What it loses is the states after it, so it is COUNTED as
    EDGE-TEMPLATE-UNTERMINATED rather than assumed not to happen."""
    n = len(src)
    j = i + 1
    while j < n:
        ch = src[j]
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if ch == '`':
            return j + 1
        if ch == '$' and j + 1 < n and src[j + 1] == '{':
            if b is not None:
                b("EDGE-TEMPLATE-INTERPOLATION")
            j += 2
            depth = 1
            while j < n and depth > 0:
                d = src[j]
                if d == '\\' and j + 1 < n:
                    j += 2
                    continue
                if d == '"' or d == "'":
                    q = d
                    j += 1
                    while j < n:
                        if src[j] == '\\' and j + 1 < n:
                            j += 2
                            continue
                        if src[j] == q:
                            j += 1
                            break
                        j += 1
                    continue
                if d == '`':
                    j = scan_template(src, j, b)
                    continue
                if d == '{':
                    depth += 1
                elif d == '}':
                    depth -= 1
                j += 1
            continue
        j += 1
    if b is not None:
        b("EDGE-TEMPLATE-UNTERMINATED")
    return n


def _es_strip(src, do_comments, do_strings, cnt=None):
    """THE ONE ECMAScript SCANNER, in two blanking modes.

    do_comments  comment text -> spaces, STRING LITERALS INTACT
    do_strings   string CONTENT -> spaces, quotes kept, comments not touched

    ONE LOOP, NOT TWO. Until cycle 9 blank_comments() and blank_strings() each
    carried their own copy of the regex/template/paren decision, and a
    decision held in two places is a decision that disagrees with itself the
    first time one copy is edited. The two exported names below are thin
    wrappers; there is one implementation.

    REGEX and TEMPLATE literals are copied VERBATIM in both modes and read as
    neither code nor comment, so a quote or a '//' inside one changes no
    state. Pass a dict as `cnt` and the SAME SINGLE LOOP reports how many
    times each state was entered and each transition taken; a census written
    as a second loop is a second thing to keep in step, which is the defect
    MIT-QML-13 exists to retire.

    LENGTH- AND LINE-PRESERVING BY CONSTRUCTION, including across a
    multi-line string: a blanked character becomes a space UNLESS it is a
    line terminator, which is emitted unchanged."""
    def b(k):
        if cnt is not None:
            cnt[k] = cnt.get(k, 0) + 1
    out = []
    i, n = 0, len(src)
    prev_ch, prev_word, gap, after_dot = None, "", False, False
    parens, paren_word, doubled = [], None, False
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            end = scan_string(src, i)
            if end is not None:
                q = c
                b("STATE-STRING-DOUBLE" if q == '"' else "STATE-STRING-SINGLE")
                # UNITS: ONE PER LITERAL. This bumps once for a literal whose
                # text contains a terminator, however many lines it crosses.
                # The awk scanner counts the SAME NAME ONCE PER LINE on which a
                # literal is still open, so 4 there is 2 here and neither is
                # wrong. Cycle-9 re-review #2 recorded that this mismatch was
                # "stated NOWHERE", confirmed by three reviewers independently;
                # it is stated here, at the other bump site, and MEASURED on
                # every run against tools/fixtures/es_scanner_divergence.expected.
                if any(ch in LINE_TERM for ch in src[i:end]):
                    b("EDGE-STRING-SPANS-LINES")
                out.append(q)
                k = i + 1
                while k < end - 1:
                    ch = src[k]
                    if ch == '\\' and k + 1 < end - 1:
                        b("EDGE-STRING-ESCAPE")
                        if do_strings:
                            # A LINE TERMINATOR SURVIVES ITS OWN ESCAPE. `\\`
                            # before a newline is a LineContinuation (and, in
                            # C++, a phase-2 splice); blanking BOTH characters
                            # deletes the newline and this function stops being
                            # line-preserving -- every line number taken out of
                            # the transformed text then shifts. Measured on
                            # tools/fixtures/strip_c.fixture: 89 lines in, 87
                            # out, and it went unseen because that fixture is
                            # in the SHELL scanner corpus and not this one.
                            out.append(' ')
                            out.append(src[k + 1] if src[k + 1] in LINE_TERM else ' ')
                        else:
                            out.append(src[k]); out.append(src[k + 1])
                        k += 2
                        continue
                    if src[k:k + 2] == '//' or src[k:k + 2] == '/*':
                        b("EDGE-COMMENT-MARKER-INSIDE-STRING")
                    if do_strings and ch not in LINE_TERM:
                        out.append(' ')
                    else:
                        out.append(ch)
                    k += 1
                out.append(src[end - 1])
                b("EDGE-STRING-CLOSED")
                i = end
                prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                continue
            # A quote that closes NOWHERE is a typo, not a literal. Emit it as
            # an ordinary character and keep scanning: blanking to end of file
            # on a typo is how a stripper blinds a whole file.
            b("EDGE-STRING-UNTERMINATED-AT-EOF")
        if c == '`':
            b("STATE-TEMPLATE-LITERAL")
            j = scan_template(src, i, b)
            out.append(src[i:j]); i = j
            prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '/':
            b("STATE-LINE-COMMENT")
            j = i
            while j < n and src[j] not in LINE_TERM:
                j += 1
            if j < n and src[j] != '\n':
                b("EDGE-COMMENT-EXOTIC-TERMINATOR")
            out.append(' ' * (j - i)); i = j
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '*':
            b("STATE-BLOCK-COMMENT")
            out.append(' '); out.append(' '); i += 2
            spans = False
            while i < n and not (src[i] == '*' and i + 1 < n and src[i + 1] == '/'):
                if src[i] in LINE_TERM:
                    spans = True
                out.append(src[i] if src[i] in LINE_TERM else ' '); i += 1
            if spans:
                b("EDGE-BLOCK-SPANS-LINES")
            if i < n:
                out.append(' '); out.append(' '); i += 2
            else:
                b("EDGE-BLOCK-UNTERMINATED")
            continue
        if c == '/':
            if rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
                j, cls_slash = scan_regex(src, i)
                if j is not None:
                    b("STATE-REGEX-LITERAL")
                    if prev_ch == ')':
                        b("EDGE-REGEX-AFTER-CONTROL-PAREN")
                    if cls_slash:
                        b("EDGE-REGEX-CHAR-CLASS")
                    out.append(src[i:j]); i = j
                    prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                    continue
                b("EDGE-REGEX-NEWLINE-ABORTED")
            elif prev_ch == ')':
                b("EDGE-DIVISION-AFTER-CALL-PAREN")
            elif prev_ch in "+-" and doubled:
                b("EDGE-DIVISION-AFTER-INCREMENT")
        if c not in WS:
            b("STATE-OUTSIDE")
            if c.isalnum() or c in "_$":
                if gap or not prev_word:
                    prev_word = c
                    after_dot = (prev_ch == '.')
                else:
                    prev_word = prev_word + c
                doubled = False
            else:
                if c == '(':
                    parens.append(prev_word)
                elif c == ')':
                    paren_word = parens.pop() if parens else None
                doubled = (c in "+-" and prev_ch == c)
                prev_word = ""
                after_dot = False
            prev_ch = c
            gap = False
        else:
            # A WORD ENDS AT WHITESPACE. Without this the accumulator ran
            # every word since the last punctuation together, so
            # `else return /re/` produced prev_word == "elsereturn", which is
            # in no keyword set and read the regex as a division -- the
            # second trigger of the cycle-9 re-review's H1.
            gap = True
        out.append(c); i += 1
    return "".join(out)


def blank_comments(src, cnt=None):
    """Comments -> spaces, line terminators preserved, STRING LITERALS INTACT."""
    return _es_strip(src, True, False, cnt)


def blank_strings(src):
    """String CONTENT -> spaces (quotes and line terminators kept). Runs on
    blank_comments() output, where regex and template literals survive."""
    return _es_strip(src, False, True)

def read(p):
    try:
        with open(p, "r", errors="replace") as fh:
            return fh.read()
    except Exception as e:
        fail("FR-27: cannot read %s (%s)" % (rel(p), e))
        return ""

# ---- (4) FAIL LOUD ON ABSENCE, never skip -------------------------------
if not os.path.isdir(qml_dir):
    fail("FR-27: %s does not exist -- this gate FAILS on absence, it never skips (AC-12.5a(4))" % rel(qml_dir))
    emit_and_exit()

files = []
for dirpath, dirnames, filenames in os.walk(qml_dir):
    for fn in sorted(filenames):
        if fn.endswith(".qml"):
            files.append(os.path.join(dirpath, fn))
files.sort()
if not files:
    fail("FR-27: zero .qml files under %s -- a gate that passes when it can see nothing is the exact failure AC-12.5a(4) was written against" % rel(qml_dir))
    emit_and_exit()

need = [
    os.path.join(sdk_qml, "QtQuick.2", "plugins.qmltypes"),
    os.path.join(sdk_qml, "QtQml", "plugins.qmltypes"),
    os.path.join(sdk_qml, "Sailfish", "Silica", "qmldir"),
    os.path.join(sdk_qml, "Sailfish", "Silica", "plugins.qmltypes"),
]
missing = [p for p in need if not os.path.isfile(p)]
if missing:
    fail("FR-27: the SDK target QML metadata is missing -- this gate FAILS rather than skipping,\n"
         "      because the provider lists must be the DEVICE's own, never the host Qt's and never\n"
         "      a hand list (ARCHITECTURE 18.2.1; stage-2 ruling: the asymmetry with the Qt 5.6\n"
         "      sweep's SKIP is deliberate and correct).\n"
         "      missing: %s\n"
         "      override the sysroot with SDK_QML=<path to .../usr/lib64/qt5/qml>" % ", ".join(missing))
    emit_and_exit()

# ---- (1) PROVIDERS, DERIVED from the SDK sysroot ------------------------
builtin = set()
for mod, path in (("QtQuick", need[0]), ("QtQml", need[1])):
    blob = read(path)
    builtin |= set(re.findall(r'"%s/([A-Za-z_][A-Za-z0-9_]*)\s+[0-9.]+"' % mod, blob))

silica = set()
for line in read(need[2]).splitlines():
    parts = line.split()
    if len(parts) == 3 and re.match(r"^[0-9]+\.[0-9]+$", parts[1]) and parts[2].endswith(".qml"):
        silica.add(parts[0])
    elif len(parts) == 4 and parts[0] in ("singleton", "internal") and re.match(r"^[0-9]+\.[0-9]+$", parts[2]):
        silica.add(parts[1])
silica |= set(re.findall(r'"Sailfish\.Silica/([A-Za-z_][A-Za-z0-9_]*)\s+[0-9.]+"', read(need[3])))
sdir = os.path.join(sdk_qml, "Sailfish", "Silica")
if os.path.isdir(sdir):
    for fn in os.listdir(sdir):
        if fn.endswith(".qml"):
            silica.add(fn[:-4])

registered = set()
if not os.path.isfile(appgraph):
    fail("FR-27: %s is missing; the harbour.sailtoilet registered-type list cannot be derived" % rel(appgraph))
    emit_and_exit()
ag = blank_comments(read(appgraph))
for m in re.finditer(r'qmlRegister(?:Singleton|Uncreatable)Type\s*<[^>]*>\s*\([^;]*?"([A-Za-z_][A-Za-z0-9_]*)"', ag, re.S):
    registered.add(m.group(1))
if not registered:
    fail("FR-27: zero registered type names parsed out of %s -- the parser has drifted (AC-12.5a(4))" % rel(appgraph))
    emit_and_exit()

# ---- MIT-QML-13(b1), THIS BLOCK'S OWN STRIPPERS -------------------------
#
# blank_comments() and blank_strings() are transformations this gate reads
# the tree through, exactly as strip_comments() is in the shell above, so the
# same invariance is asserted for them -- and one step STRONGER, because
# these two claim BYTE-OFFSET preservation, not merely line preservation:
# every reported line number here is computed by counting newlines up to an
# offset in the transformed text, so a transformation that shortens the text
# moves every offset after it and every number this block prints becomes
# wrong in silence. Asserted before a single file is scanned.
#
# NOT THE SAME CORPUS AS THE SHELL HALF'S, and the sentence that said it was
# has been corrected (cycle-6 stage-5 ROUND 3). The shell's corpus is
# qml/**/*.qml + src/search/SearchController.cpp + the (b2) fixture; THIS
# one is qml/**/*.qml + src/app/AppGraph.cpp + the (b2) fixture. Two
# scanners, two corpora, two assertions -- which is why each states its own
# rather than referring to the other's.
#
# THE NON-VACUITY GUARD IS A SHAPE CENSUS, NEVER A FILE COUNT (v1.9.3
# §7.12.1). What stood here was `b1_n < 20`, and 20 files containing no
# instance of the shape is the "empty or gutted corpus" its own message warns
# about. The census counts, over the corpus just measured, every state
# blank_comments() enters and every transition it takes, and FAILS naming any
# that reads zero; it also FAILS if the loop bumps a counter PY_SHAPES does
# not declare, so the declaration cannot fall behind the scanner either. The
# (b2) fixture is in this corpus for the same reason it is in the shell's:
# measured 2026-09-16, the shipped half carries no block comment at all.
b1_n = 0
b1_cnt = dict.fromkeys(PY_SHAPES, 0)
for b1_f in files + [appgraph, fixture_qml, fixture_js, fixture_js_eof]:
    b1_raw = read(b1_f)
    b1_bc  = blank_comments(b1_raw, b1_cnt)
    b1_bs  = blank_strings(b1_bc)
    if len(b1_bc) != len(b1_raw) or b1_bc.count("\n") != b1_raw.count("\n"):
        fail("MIT-QML-13(b1): blank_comments() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out). It may blank a character; it may never remove one, "
             "because every line number this block prints is an OFFSET counted in the transformed text."
             % (rel(b1_f), len(b1_raw), b1_raw.count("\n"), len(b1_bc), b1_bc.count("\n")))
    if len(b1_bs) != len(b1_bc) or b1_bs.count("\n") != b1_bc.count("\n"):
        fail("MIT-QML-13(b1): blank_strings() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out)."
             % (rel(b1_f), len(b1_bc), b1_bc.count("\n"), len(b1_bs), b1_bs.count("\n")))
    b1_n += 1
b1_undeclared = sorted(set(b1_cnt) - set(PY_SHAPES))
if b1_undeclared:
    fail("MIT-QML-13(b1): blank_comments() counted state(s) PY_SHAPES does not declare: %s. The census "
         "and the scanner have drifted; declare them, then give the corpus a case for each."
         % ", ".join(b1_undeclared))
b1_zero = sorted(k for k in PY_SHAPES if b1_cnt.get(k, 0) == 0)
if b1_zero:
    fail("MIT-QML-13(b1): the corpus just measured (%d file(s)) contains NO INSTANCE of: %s. The invariance "
         "held over a corpus that cannot exhibit its own failure, which is not a measurement "
         "(THREAT_MODEL v1.9.3 §7.12.1). Restore tools/fixtures/strip_comments.fixture to this corpus, or "
         "add a case for a state the scanner has newly learned."
         % (b1_n, ", ".join(b1_zero)))
# ---- MIT-QML-13(b2) FOR THE ECMAScript SCANNER: THE OUTPUT ORACLE ------
#
# CYCLE-9 RE-REVIEW, M4. Until this block existed, strip_js.fixture called
# itself "the pinned input" and NOTHING PINNED THE OUTPUT. Its only
# assertions were the (b1) length/newline invariance -- TAUTOLOGICAL for the
# regex and template paths, because `out.append(src[i:j]); i = j` cannot
# change a length -- and "every shape name non-zero", which catches a state
# NEVER ENTERED and cannot catch a state that is entered and does the WRONG
# THING. Review mutated scan_regex to set cls_slash on every '[' and the gate
# stayed green. That is H1's class exactly: H1 was a state entered with the
# wrong answer, not a state missing.
#
# SO THE PIN IS THREE-PART AND THE THIRD PART IS THE COUNTS. Two output
# sections cannot see a mutation that only moves a counter; the census
# section can, and it is compared with the same byte comparison.
#
# The pinned file is COMMITTED, so a change to what the scanner reads arrives
# in the diff as a change to a recorded artefact rather than as a silent
# change to what every caller of blank_comments()/blank_strings() sees.
js_cnt = dict.fromkeys(PY_SHAPES, 0)
for js_f in (fixture_js, fixture_js_eof):
    js_exp = js_f + ".expected"
    if not os.path.isfile(js_f) or os.path.getsize(js_f) == 0 \
       or not os.path.isfile(js_exp) or os.path.getsize(js_exp) == 0:
        fail("MIT-QML-13(b2): the ECMAScript fixture pair %s{,.expected} is missing or empty, so the\n"
             "      regex-vs-division decision, the template states and the multi-line-string reading --\n"
             "      every one of which was found FAIL-OPEN during cycle 9 -- are unpinned, and the (b1)\n"
             "      census below goes inert with them (nothing else in any corpus carries these shapes)."
             % rel(js_f))
        emit_and_exit()
    js_src = read(js_f)
    js_one = dict.fromkeys(PY_SHAPES, 0)
    js_bc = blank_comments(js_src, js_one)
    js_bs = blank_strings(js_bc)
    for js_k, js_v in js_one.items():
        js_cnt[js_k] = js_cnt.get(js_k, 0) + js_v
    js_parts = ["[blank_comments]\n", js_bc if js_bc.endswith("\n") else js_bc + "\n",
                "[blank_strings]\n",  js_bs if js_bs.endswith("\n") else js_bs + "\n",
                "[census]\n"]
    js_parts += ["%s\t%d\n" % (k, js_one.get(k, 0)) for k in PY_SHAPES]
    js_have = "".join(js_parts)
    js_want_all = read(js_exp)
    js_at = js_want_all.find("[blank_comments]\n")
    if js_at < 0:
        fail("MIT-QML-13(b2): %s carries no [blank_comments] section marker, so there is nothing to\n"
             "      compare against. The pin is the artefact, not the file name." % rel(js_exp))
    elif js_have != js_want_all[js_at:]:
        js_a = js_want_all[js_at:].split("\n")
        js_b = js_have.split("\n")
        js_k = 0
        while js_k < len(js_a) and js_k < len(js_b) and js_a[js_k] == js_b[js_k]:
            js_k += 1
        fail("MIT-QML-13(b2): the ECMAScript scanner no longer matches %s.\n"
             "      Either the scanner changed behaviour or the fixture moved; neither may pass silently,\n"
             "      because blank_comments()/blank_strings() are how EVERY rule in this file reads the tree --\n"
             "      limb (vi)'s delegation scan among them. The three sections pin, in order, the\n"
             "      comment-blanked text, the string-blanked text, and the census COUNTS (the counts are in\n"
             "      the pin because a mutation that only moves a counter moves neither output).\n"
             "      first difference at section-relative line %d:\n"
             "        expected: %s\n"
             "        got     : %s"
             % (rel(js_exp), js_k + 1,
                (js_a[js_k] if js_k < len(js_a) else "<end of file>")[:160],
                (js_b[js_k] if js_k < len(js_b) else "<end of file>")[:160]))
    js_undeclared = sorted(set(js_one) - set(PY_SHAPES))
    if js_undeclared:
        fail("MIT-QML-13(b2): the ECMAScript scanner counted state(s) PY_SHAPES does not declare on %s: %s."
             % (rel(js_f), ", ".join(js_undeclared)))

if findings: emit_and_exit()
print("note: MIT-QML-13(b1) FR-27 block: blank_comments/blank_strings are byte- and line-preserving over "
      "all %d file(s) in this block's corpus, and that corpus contains at least one instance of each of "
      "the %d states and transitions they implement" % (b1_n, len(PY_SHAPES)))
print("note: MIT-QML-13(b2) FR-27 block: the ECMAScript scanner matches BOTH pinned .expected files "
      "(strip_js, strip_js_eof) byte for byte in all THREE sections -- the comment-blanked text, the "
      "string-blanked text and the %d census counts (%d regex literal(s), %d after a control-flow paren, "
      "%d division(s) after a call paren or an increment, %d template literal(s), %d interpolation(s), "
      "%d multi-line string(s), %d unterminated-at-EOF, %d exotic comment terminator(s))"
      % (len(PY_SHAPES), js_cnt.get("STATE-REGEX-LITERAL", 0),
         js_cnt.get("EDGE-REGEX-AFTER-CONTROL-PAREN", 0),
         js_cnt.get("EDGE-DIVISION-AFTER-CALL-PAREN", 0) + js_cnt.get("EDGE-DIVISION-AFTER-INCREMENT", 0),
         js_cnt.get("STATE-TEMPLATE-LITERAL", 0),
         js_cnt.get("EDGE-TEMPLATE-INTERPOLATION", 0),
         js_cnt.get("EDGE-STRING-SPANS-LINES", 0),
         js_cnt.get("EDGE-STRING-UNTERMINATED-AT-EOF", 0),
         js_cnt.get("EDGE-COMMENT-EXOTIC-TERMINATOR", 0)))

# ---- per-file scan ------------------------------------------------------
dir_qml = {}
for f in files:
    dir_qml.setdefault(os.path.dirname(f), {})[os.path.basename(f)[:-4]] = f

n_dir_edges = 0
n_resolved_urls = 0
n_qml_literals = 0
n_types_checked = 0
n_silica_files = 0
repo_types  = {}
cross_edges = {}
import_dirs = {}

for f in files:
    src   = read(f)
    code  = blank_comments(src)
    nostr = blank_strings(code)
    r     = rel(f)

    dir_imports, mod_imports = [], set()
    for line in code.splitlines():
        # A QUALIFIED import (`import X as Y`) puts every type behind `Y.`,
        # and `Y.Type {` is excluded by the instantiation regex's negative
        # look-behind -- so such a file would be scanned and found clean
        # without a single type having been checked. There are none in this
        # tree. Refuse loudly rather than pass silently (AC-12.5a(4)).
        if re.match(r'\s*import\s+\S+(\s+[0-9.]+)?\s+as\s+[A-Za-z_]', line):
            fail("FR-27 %s: qualified import (`as`) -- this gate cannot see types used through an\n"
                 "      import qualifier, so it would scan this file and find nothing. Refusing rather than\n"
                 "      passing vacuously: %s" % (r, line.strip()))
            continue
        m = re.match(r'\s*import\s+"([^"]+)"', line)
        if m:
            target = os.path.normpath(os.path.join(os.path.dirname(f), m.group(1)))
            if not os.path.isdir(target):
                fail("FR-27 %s: import \"%s\" names a directory that does not exist (%s)" % (r, m.group(1), rel(target)))
            else:
                dir_imports.append(target)
                n_dir_edges += 1
            continue
        m = re.match(r'\s*import\s+([A-Za-z_][A-Za-z0-9_.]*)\s+[0-9.]+', line)
        if m:
            mod_imports.add(m.group(1))
    import_dirs[f] = sorted(set(dir_imports))
    if "Sailfish.Silica" in mod_imports:
        n_silica_files += 1

    provide = {}
    for t in builtin:
        provide[t] = None
    if "Sailfish.Silica" in mod_imports:
        for t in silica:
            provide[t] = None
    for t, pf in dir_qml.get(os.path.dirname(f), {}).items():
        if pf != f:
            provide[t] = pf
    for d in dir_imports:
        for t, pf in dir_qml.get(d, {}).items():
            if pf != f:
                provide[t] = pf

    repo_types[f]  = []
    cross_edges[f] = []
    # (2) RESOLVABILITY, not characters. Comments stripped and string
    # literals blanked first, so a comment or a string containing "Foo {"
    # is not a type use. The negative look-behind excludes qualified enums
    # (Text.PlainText) and member access; a JS object literal is never
    # preceded by a capitalised identifier in this tree.
    for m in re.finditer(r'(?<![A-Za-z0-9_.])([A-Z][A-Za-z0-9_]*)\s*\{', nostr):
        t = m.group(1)
        n_types_checked += 1
        if (r, t) in exceptions:
            continue
        if t in registered:
            fail("FR-27 %s: '%s' is a harbour.sailtoilet singleton/uncreatable type and is INSTANTIATED here;\n"
                 "      the device refuses that creation and the whole document fails to create" % (r, t))
            continue
        if t not in provide:
            fail("FR-27 %s: '%s' is not resolvable from this file's imports %s\n"
                 "      (this is the BUG-08 class: an unresolvable type is a component-creation error,\n"
                 "       not a warning -- the engine aborts creation of the WHOLE document)"
                 % (r, t, sorted(mod_imports) + ['"%s"' % rel(d) for d in dir_imports]))
            continue
        pf = provide[t]
        if pf is not None:
            repo_types[f].append((t, pf))
            if os.path.dirname(pf) != os.path.dirname(f):
                cross_edges[f].append((os.path.dirname(pf), t, pf))

    # (2b) DECLARED types, not just instantiated ones. `property Foo x`,
    # `property list<Foo> xs` and `signal s(Foo v)` are ALSO "Foo is not a
    # type" -- byte-identical engine error, same whole-document blanking as
    # BUG-08 -- and the `Name {` regex above cannot see any of them. Found by
    # stage-5 review by evading the gate; measured against a real QQmlEngine
    # (`property NoSuchType broken` => ":2 NoSuchType is not a type", create
    # fails, document blank). Value types are lowercase (int, real, string,
    # var, url, alias, ...) so the uppercase test selects exactly the object
    # types that have to resolve.
    declared = []
    for m in re.finditer(r'(?:^|[\n;{])\s*(?:default\s+)?(?:readonly\s+)?property\s+'
                         r'(?:list\s*<\s*)?([A-Za-z_][A-Za-z0-9_]*)\s*>?\s+[A-Za-z_]', nostr):
        declared.append((m.group(1), "property type"))
    for m in re.finditer(r'(?:^|[\n;{])\s*signal\s+[A-Za-z_][A-Za-z0-9_]*\s*\(([^)]*)\)', nostr):
        for param in m.group(1).split(","):
            parts = param.split()
            if len(parts) == 2:
                declared.append((parts[0], "signal parameter type"))
    for (t, what) in declared:
        if not t[:1].isupper():
            continue
        if (r, t) in exceptions:
            continue
        if t in registered:
            continue        # legal as a declared type; the reference check below covers the missing import
        if t not in provide:
            fail("FR-27 %s: '%s' is used as a %s but is not resolvable from this file's imports %s\n"
                 "      (same engine error and same whole-document blanking as an unresolvable\n"
                 "       instantiation -- this is the BUG-08 class in its non-instantiating form)"
                 % (r, t, what, sorted(mod_imports) + ['"%s"' % rel(d) for d in dir_imports]))
            continue
        pf = provide[t]
        if pf is not None and os.path.dirname(pf) != os.path.dirname(f):
            # reachability is reachability: a cross-directory type named in a
            # declaration widens the same edge set MIT-QML-09 pins.
            repo_types[f].append((t, pf))
            cross_edges[f].append((os.path.dirname(pf), t, pf))

    # A registered name REFERENCED without its module import is a
    # ReferenceError at bind time -- the same "green on the host, blank on
    # the device" shape one rung down from an unresolvable type.
    if "harbour.sailtoilet" not in mod_imports:
        for name in sorted(registered):
            if (r, name) in exceptions:
                continue
            if re.search(r'(?<![A-Za-z0-9_.])%s(?![A-Za-z0-9_])' % re.escape(name), nostr):
                fail("FR-27 %s: references the registered type '%s' without 'import harbour.sailtoilet 1.0'\n"
                     "      (a ReferenceError at bind time -- works on a host with the module loaded, blank on the device)" % (r, name))

    # (3) FILE REFERENCES. A mistyped page path blanks a page exactly the
    # way a missing import does, and nobody had noticed that this class
    # existed until cycle 5.
    for m in re.finditer(r'Qt\.resolvedUrl\s*\(([^)]*)\)', code):
        arg = m.group(1).strip()
        lit = re.match(r'^"([^"]*)"$|^\'([^\']*)\'$', arg)
        if not lit:
            fail("FR-27 %s: Qt.resolvedUrl(%s) -- the argument is not a string literal, so it cannot be\n"
                 "      checked. Add a justified exception to the exceptions= block if this is ever legitimate." % (r, arg))
            continue
        target = lit.group(1) if lit.group(1) is not None else lit.group(2)
        n_resolved_urls += 1
        if (r, target) in exceptions:
            continue
        p = os.path.normpath(os.path.join(os.path.dirname(f), target))
        if not os.path.isfile(p):
            fail("FR-27 %s: Qt.resolvedUrl(\"%s\") names a file that does not exist (%s)" % (r, target, rel(p)))

    # (3b) EVERY .qml STRING LITERAL, not only the Qt.resolvedUrl ones.
    # `pageStack.push("AboutPag.qml")` is valid QML -- the URL resolves
    # against the calling file -- and blanks the pushed page exactly the way
    # a mistyped Qt.resolvedUrl does. AC-12.5a(3)'s stated property is "a
    # mistyped page path", not "a mistyped Qt.resolvedUrl argument"; scanning
    # the literals rather than one call shape also covers Loader.source,
    # Component.source and Qt.createComponent() without enumerating them.
    # Eleven literals today, the same eleven -- so this is behaviour-neutral
    # on the current tree and closes the class going forward.
    for m in re.finditer(r'"([^"\n]*\.qml)"|\'([^\'\n]*\.qml)\'', code):
        target = m.group(1) if m.group(1) is not None else m.group(2)
        n_qml_literals += 1
        if (r, target) in exceptions:
            continue
        p = os.path.normpath(os.path.join(os.path.dirname(f), target))
        if not os.path.isfile(p):
            fail("FR-27 %s: the string literal \"%s\" names a .qml file that does not exist (%s).\n"
                 "      A mistyped page path blanks that page exactly the way a missing import\n"
                 "      blanks a document; it does not have to go through Qt.resolvedUrl to do it." % (r, target, rel(p)))

# ---- (4) POSITIVE COUNTS: a silently broken parser cannot pass ----------
rootfile = os.path.join(qml_dir, "harbour-sailtoilet.qml")
if rootfile not in files:
    fail("FR-27: the scan did not see qml/harbour-sailtoilet.qml; the file set is not the shipped tree")
if len(builtin) < 50:
    fail("FR-27: only %d QtQuick/QtQml provider names parsed out of the SDK qmltypes -- parser drift" % len(builtin))
if len(silica) < 50:
    fail("FR-27: only %d Sailfish.Silica provider names parsed out of the SDK qmldir/qmltypes -- parser drift" % len(silica))
if n_dir_edges < 1:
    fail("FR-27: zero directory-import edges seen; the import parser has drifted (AC-12.5a(4))")
if n_resolved_urls < 1:
    fail("FR-27: zero Qt.resolvedUrl string literals seen; the file-reference parser has drifted (AC-12.5a(4))")
if n_qml_literals < 1:
    fail("FR-27: zero \".qml\" string literals seen; the file-reference parser has drifted (AC-12.5a(4))")
if n_types_checked < 50:
    fail("FR-27: only %d instantiated type use(s) checked across %d file(s) -- the instantiation regex\n"
         "      has drifted and the gate would be scanning files without checking anything. This is the\n"
         "      one positive count the original block was missing (stage-5 finding); today's tree is\n"
         "      well over 100." % (n_types_checked, len(files)))
if n_silica_files < 1:
    fail("FR-27: zero files import Sailfish.Silica; the import parser has drifted (AC-12.5a(4))")

# ---- edge output: the ONE source MIT-QML-09's two clauses read ----------
recs = []
for f in files:
    for d in import_dirs.get(f, []):
        recs.append("IMPORTDIR\t%s\t%s" % (rel(f), rel(d)))
    for (pd, t, pf) in sorted(set(cross_edges.get(f, []))):
        recs.append("XTYPE\t%s\t%s\t%s\t%s" % (rel(f), rel(pd), t, rel(pf)))
    # USES: the FULL in-repo instantiation graph (same-directory edges too, not
    # only the cross-directory ones XTYPE carries). The FR-32 section below
    # propagates capabilities up this graph, and it must be the SAME graph
    # closure_of() walks -- a second derivation would be a second answer.
    for (t, pf) in sorted(set(repo_types.get(f, []))):
        recs.append("USES\t%s\t%s" % (rel(f), rel(pf)))

def closure_from(start):
    # THE ONE WALK. Both closure_of() (a directory root, MIT-QML-09(a)) and
    # closure_of_file() (a single surface root, MIT-QML-12) go through here,
    # over repo_types -- the SAME graph the USES records above carry. A
    # second walk would be a second answer, and the point of deriving a
    # closure at all is that there is only one.
    seen, work = set(start), list(start)
    while work:
        cur = work.pop()
        for (_t, pf) in repo_types.get(cur, []):
            if pf not in seen:
                seen.add(pf); work.append(pf)
    return sorted(rel(x) for x in seen)

def closure_of_file(filerel):
    # MIT-QML-12 / AC-14.30 (cycle 7). MIT-QML-07(a)'s MouseArea list was a
    # HAND-MAINTAINED closure last derived in cycle 3 -- three file names,
    # `pages/MapPage.qml 0`, `components/MapView.qml 0`,
    # `components/MapMarkerLayer.qml 1`. A file-scoped list cannot STATE the
    # property it is there for: the property is about the map SURFACE, and a
    # surface is a file plus everything it instantiates, transitively.
    # SettingsPage's cycle-6 edge into qml/components/ is the proof that the
    # reachable set moves without anybody editing the list. So the scope is
    # derived from the import/instantiation graph this gate already builds,
    # and the rule is asserted over the DERIVED set.
    p = os.path.join(root, filerel)
    if p not in files:
        fail("MIT-QML-12/AC-14.30: %s is not in the scanned qml file set, so the map surface's\n"
             "      reachable set cannot be derived. An underivable closure is a FAIL, never a skip." % filerel)
        return []
    return closure_from([p])

def closure_of(dirrel):
    # RECURSIVE, and it must stay recursive. The greps this closure replaced
    # were `grep -rn <token> "$qml/cover"` (T-Q21), i.e. the SUBTREE; an
    # exact os.path.dirname() match would scope it to the top level only, so
    # qml/cover/parts/Sneaky.qml would be scanned by the OLD gate and skipped
    # by the NEW one -- a net LOSS of coverage from the change meant to widen
    # it. RULED (THREAT_MODEL v1.8.1 §7.9.2, MIT-QML-09(a1)-(a3)): "the
    # directory's own *.qml files" means UNDER, never IN; the subtree reading
    # is RATIFIED, a dirname equality and a cover glob are BOTH forbidden
    # implementations by name, and "no subdirectories today" licenses neither.
    base  = os.path.join(root, dirrel)
    return closure_from([f for f in files if f == base or f.startswith(base + os.sep)])

gated_dirs = ["qml/cover"]
for gd in gated_dirs:
    recs.append("CLOSURE\t%s\t%s" % (gd, " ".join(closure_of(gd))))

# MIT-QML-12 / AC-14.30: the FILE-rooted closures. One today -- the map
# surface. Adding a surface here is what makes a rule scoped to it derived
# rather than hand-listed.
gated_files = ["qml/pages/MapPage.qml"]
for gf in gated_files:
    recs.append("FCLOSURE\t%s\t%s" % (gf, " ".join(closure_of_file(gf))))

with open(edge_out, "w") as fh:
    fh.write("\n".join(recs) + ("\n" if recs else ""))

# ---- output -------------------------------------------------------------
for m in findings:
    print("FAIL: " + m)

if not findings:
    print("note: FR-27 scanned %d qml file(s); providers: %d QtQuick/QtQml, %d Sailfish.Silica, %d registered"
          % (len(files), len(builtin), len(silica), len(registered)))
    print("note: FR-27 %d directory-import edge(s), %d Qt.resolvedUrl literal(s), %d \".qml\" literal(s), %d Silica-importing file(s)"
          % (n_dir_edges, n_resolved_urls, n_qml_literals, n_silica_files))
    print("note: FR-27 %d instantiated type use(s) checked" % n_types_checked)
    xs = [ln for ln in recs if ln.startswith("XTYPE")]
    if xs:
        print("note: FR-27 cross-directory edge list (FR-31 / OQ-20 -- MIT-QML-09 reads THIS, never a hand list):")
        for ln in xs:
            _, ff, dd, tt, _pf = ln.split("\t")
            print("        %s -> %s/: %s" % (ff, dd, tt))
    for gd in gated_dirs:
        cl = closure_of(gd)
        print("note: FR-27 closure of %s/ = %d file(s): %s" % (gd, len(cl), " ".join(cl)))
    for gf in gated_files:
        cl = closure_of_file(gf)
        print("note: FR-27 closure of %s = %d file(s) (MIT-QML-12 reads THIS, never a hand list): %s"
              % (gf, len(cl), " ".join(cl)))

sys.exit(1 if findings else 0)
FR27PY
)"

if ! python3 -c "$fr27_py" "$root" "$fr27_edges" "$SDK_QML" "$fr27_exceptions"; then
  fail=1
fi

# ---- MIT-QML-09 (cycle 5, OQ-20 ruled in THREAT_MODEL §7.8.1) ----------
#
# (b) THE POSITIVE PIN. BUG-08's import gives qml/cover/ its FIRST edge out
# of its own directory. The set of directories the qml/cover/ SUBTREE imports
# (UNDER, never IN -- §7.9.2; the awk below matches ^qml/cover/) must be
# EXACTLY {qml/components}, the types EXACTLY {FactBadge}. Any widening is a build
# failure at the moment it is WRITTEN, so the pin and the Q-7 row in
# docs/pipeline/THREAT_MODEL.md move together -- the MIT-POL-01 inventory
# discipline applied to an import edge. Both sets are read from the FR-27
# gate's own edge output above, never hand-written.
echo "== MIT-QML-09(b) the cover's cross-directory edge set is pinned =="
if [ ! -s "$fr27_edges" ]; then
  echo "FAIL: MIT-QML-09 -- the FR-27 gate produced no edge output, so neither the pin nor the"
  echo "      closure can be computed. An unresolvable edge set is a FAIL, never a skip."
  fail=1
else
  q9_dirs="$(awk -F'\t' '$1=="IMPORTDIR" && $2 ~ /^qml\/cover\// { print $3 }' "$fr27_edges" | sort -u | tr '\n' ' ' | sed 's/ *$//')"
  q9_types="$(awk -F'\t' '$1=="XTYPE" && $2 ~ /^qml\/cover\// { print $4 }' "$fr27_edges" | sort -u | tr '\n' ' ' | sed 's/ *$//')"
  if [ "$q9_dirs" != "qml/components" ]; then
    echo "FAIL: MIT-QML-09(b) -- qml/cover/ imports the directory set {$q9_dirs};"
    echo "      it is pinned at exactly {qml/components}. Widening the cover's reach is a deliberate"
    echo "      act: move this pin and the Q-7 row in docs/pipeline/THREAT_MODEL.md together."
    fail=1
  fi
  if [ "$q9_types" != "FactBadge" ]; then
    echo "FAIL: MIT-QML-09(b) -- qml/cover/ instantiates the cross-directory type set {$q9_types};"
    echo "      it is pinned at exactly {FactBadge}. See THREAT_MODEL.md §7.8.1 / Q-7: nine of the"
    echo "      fourteen files in qml/components/ name an identifier the cover is forbidden to use."
    fail=1
  fi
fi

# (a) THE CLOSURE. This is the load-bearing half. MIT-POS-01(c) and AC-7.4
# assert a property of the COVER; they were enforced by grep over the
# DIRECTORY. After the import edge the cover's reachable set is its own
# files PLUS the defining file of every type it instantiates across the
# boundary, transitively. Writing `MapMarkerLayer { }` into CoverPage.qml
# would hold a live PositionService while ZERO occurrences of that string
# exist under qml/cover/ -- a route AROUND the gate, which NG-37 forbids.
#
# CONSEQUENCE, stated here so it is not a surprise later: a component
# reachable from the cover INHERITS the cover's restrictions.
# qml/components/FactBadge.qml may not gain a Timer {, a ClockService/nowUtc
# read, an OpenNow/ClosedNow reference, a PositionService/PositionDemand
# reference or a raw record.<tag> read -- even though ToiletDelegate also
# uses it and would have no such restriction. That is the correct semantics
# (the restriction follows the reachability), and (b) above is the escape
# hatch: a component that needs those things must simply stay out of the
# cover's reached set, and the pin says so at build time.
cover_closure=""
if [ -s "$fr27_edges" ]; then
  cover_closure="$(awk -F'\t' '$1=="CLOSURE" && $2=="qml/cover" { print $3 }' "$fr27_edges")"
fi
cover_closure_n="$(printf '%s\n' $cover_closure | grep -c . || true)"
if [ "$cover_closure_n" -lt 2 ] || ! printf '%s\n' $cover_closure | grep -qx 'qml/cover/CoverPage.qml'; then
  echo "FAIL: MIT-QML-09(a) -- the FR-27 gate produced no usable closure for qml/cover/ (saw"
  echo "      $cover_closure_n file(s): ${cover_closure:-<none>}). A type whose defining file cannot be resolved"
  echo "      is a FAIL, never a skip: the closure is the only thing that re-establishes"
  echo "      MIT-POS-01's property across the cover's first import edge."
  fail=1
fi

# RAW grep over the closure, comments included -- exactly what the directory
# form was, only correctly scoped. A comment naming one of these identifiers
# is the shape of a future edit that uses it.
closure_grep() {
  # $1 = -F or -E, $2 = pattern. Prints "<relpath>:<line>:<text>".
  #
  # MIT-QML-13(c) RAW SITE for every caller, chosen, and it is the form the
  # (c) row itself cites as correct: A COMMENT IS THE DEFECT HERE. A comment
  # naming ClockService, PositionService, a Timer or a raw record.<tag> on
  # the cover is the shape of the future edit that renders it; the reason is
  # spelled out in full at the AC-11.20a/OQ-12 caller below.
  local mode="$1" pat="$2" f
  for f in $cover_closure; do
    [ -f "$root/$f" ] || continue
    grep -n "$mode" -- "$pat" "$root/$f" 2>/dev/null | sed "s|^|$f:|"
  done
}

# ---- MIT-QML-04: no dynamic code, no web engine, no QtLocation -------
echo "== MIT-QML-04 forbidden constructs =="
report 'eval('              'MIT-QML-04: dynamic code evaluation'
report 'new Function('      'MIT-QML-04: dynamic code evaluation'
report 'Qt.createQmlObject(' 'MIT-QML-04: QML built from a runtime string'
report 'Qt.include('        'MIT-QML-04: runtime script inclusion'
report 'XMLHttpRequest'     'MIT-QML-04/MIT-NET-04: all HTTP goes through NetworkAccess'
report 'WebView'            'MIT-QML-04: no web engine in this app'
report 'import QtWebKit'    'MIT-QML-04: no web engine in this app'
report 'import QtWebEngine' 'MIT-QML-04: no web engine in this app'
report 'import QtLocation'  'MIT-QML-04/ADR-003: QtLocation is unusable and disallowed'
report 'import Sailfish.WebView' 'MIT-QML-04: no web engine in this app'

# ---- MIT-QML-05: no link activation on record-bound text -------------
echo "== MIT-QML-05 link handling =="
report 'onLinkActivated'    'MIT-QML-05: no link handler on record-derived text'
report 'linkActivated'      'MIT-QML-05: no link handler on record-derived text'

# ---- MIT-QML-04 (rest): dynamic component / Loader sources -----------
report 'Qt.createComponent(' 'MIT-QML-04: component built at runtime'
# A Loader whose source is not a literal string is the other half of the
# rule; the app has no Loader at all, so any appearance is worth a look.
report 'Loader {'            'MIT-QML-04: no Loader is expected in this app'

# ---- MIT-QML-01: record-bound text must be explicitly PlainText ------
#
# This is the gate for the threat model's ONE Critical inherent threat
# (T-N03): Qt's default Text.AutoText heuristically renders <b>, <a href>
# and <img src="https://attacker/x">, and an <img> makes the QML engine
# fetch a third-party URL. Every tag value in this app is attacker-editable
# (anyone can edit OpenStreetMap), so a single Label that forgets
# textFormat is a tracking beacon planted in a public dataset.
#
# §7 named this gate as MIT-QML-01's verification method and it was never
# written. It matters more than usual here because the QML test suites that
# were supposed to prove the same property cannot currently run.
#
# Rule: within a Label{...}/Text{...} block, if `text:` mentions anything
# record-derived, that same block must set textFormat: Text.PlainText.
echo "== MIT-QML-01 record-bound text is PlainText =="

# Blunt companion rule: this app renders NO rich text anywhere, so any
# textFormat other than PlainText is wrong by construction.
report 'Text.AutoText'    'MIT-QML-01: AutoText renders attacker-controlled markup'
report 'Text.StyledText'  'MIT-QML-01: StyledText renders attacker-controlled markup'
report 'Text.RichText'    'MIT-QML-01: RichText renders attacker-controlled markup'

# Unambiguous record accessors only. NOTE the DOUBLED backslashes: this
# string is handed to awk with -v, and awk processes escape sequences in the
# value before it ever becomes a regex, so a single \. arrives as a bare .
# (= "any character"). With bare role names such as \.access in the list
# that made "step-free access" in a qsTr() literal match, and the gate
# reported four TextSwitch descriptions as record bindings.
record_re='record\\.|model\\.|ToiletModel\\.|modelData\\.'

qml01_hits=$(while IFS= read -r f; do
  strip_comments "$f" | awk -v file="${f#$root/}" -v rre="$record_re" '
    # Track the element block opened by a Label {  or  Text {  line.
    # Deliberately NO "next" here: a one-line "Label { text: record.name }"
    # opens and closes on the same line, and skipping the rest of it made
    # the gate blind to exactly that form.
    depth == 0 && $0 ~ /(^|[^A-Za-z0-9_])(Label|Text)[[:space:]]*\{/ {
      depth = 1; start = NR; plain = 0; rec = 0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      if ($0 ~ /textFormat[[:space:]]*:[[:space:]]*Text\.PlainText/) plain = 1
      if ($0 ~ /text[[:space:]]*:/ && $0 ~ rre) rec = 1
      depth = n - m
      if (depth <= 0) {
        if (rec && !plain)
          printf "%s:%d: Label/Text bound to record data without textFormat: Text.PlainText\n", file, start
        depth = 0
      }
      next
    }
    depth > 0 {
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}"); depth += n - m
      if ($0 ~ /textFormat[[:space:]]*:[[:space:]]*Text\.PlainText/) plain = 1
      if ($0 ~ /text[[:space:]]*:/ && $0 ~ rre) rec = 1
      if (depth <= 0) {
        if (rec && !plain)
          printf "%s:%d: Label/Text bound to record data without textFormat: Text.PlainText\n", file, start
        depth = 0
      }
    }
  '
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$qml01_hits" ]; then
  echo "FAIL: MIT-QML-01 -- record-bound text without an explicit textFormat"
  echo "$qml01_hits"
  fail=1
fi

# ---- MIT-QML-02: no record text into textFormat-less Silica ----------
# PageHeader.title/description, CoverPlaceholder.text, DetailItem.value,
# TextSwitch, ViewPlaceholder, SectionHeader, RemorseItem: none of these
# expose textFormat on the element that actually renders, so a record
# string reaching them is unprotectable.
echo "== MIT-QML-02 record text into textFormat-less Silica =="
qml02_hits=$(while IFS= read -r f; do
  strip_comments "$f" | awk -v file="${f#$root/}" -v rre="$record_re" '
    # Only these component types matter: none of them exposes textFormat on
    # the element that actually renders, so a record string reaching one is
    # unprotectable. (A Label inside such a block is fine and common --
    # DetailPage puts the toilet name in its own PlainText Label -- so the
    # scan stops at the first nested element.)
    depth == 0 && $0 ~ /(^|[^A-Za-z0-9_])(PageHeader|SectionHeader|DetailItem|CoverPlaceholder|TextSwitch|ComboBox|ViewPlaceholder|RemorseItem|RemorsePopup|Notification)[[:space:]]*\{/ {
      depth = 1; start = NR
      if ($0 ~ /(title|description|value|hintText|text)[[:space:]]*:/ && $0 ~ rre)
        printf "%s:%d: record data bound to a component with no textFormat\n", file, NR
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth = n - m
      if (depth <= 0) depth = 0
      next
    }
    depth > 0 {
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      if (n == 0 && $0 ~ /^[[:space:]]*(title|description|value|hintText|text)[[:space:]]*:/ && $0 ~ rre)
        printf "%s:%d: record data bound to a component with no textFormat\n", file, NR
      depth += n - m
      if (depth <= 0) depth = 0
    }
  '
done < <(find "$qml" -name '*.qml') 2>/dev/null)

# MIT-QML-21(a): the ONE named exception to MIT-QML-02 (AC-21.1). The
# Language ComboBox on SettingsPage lists the language names from
# AppSettings.languageOptions(), constant endonyms compiled into C++ and
# never record data, so its `text: modelData.name` is not a record string.
# Exactly one MIT-QML-02 hit is dropped, and only when ALL of these hold on
# the comment-stripped file:
#   (a1) exactly one line, trimmed, is `text: modelData.name`, and it is
#        exactly one MIT-QML-02 hit;
#   (a2) the innermost ComboBox block that holds that line has exactly one
#        `model:` line, and that line, trimmed, is `model: page.languageOptions`;
#        and the file has exactly one line, trimmed,
#        `readonly property var languageOptions: AppSettings.languageOptions()`
#        -- READONLY, so no QML assignment can swap the endonym list for
#        record data under the exception (the non-readonly form FAILS).
# Any other shape is a FAIL: zero matches means the exception is stale,
# two or more means it would be covering something it was not written for.
echo "== MIT-QML-21(a) named exception to MIT-QML-02 =="
q21_rel="qml/pages/SettingsPage.qml"
q21_file="$root/$q21_rel"
q21_bad() { echo "FAIL: MIT-QML-21(a) -- $*"; fail=1; }
if [ ! -f "$q21_file" ]; then
  q21_bad "$q21_rel is missing, so the named MIT-QML-02 exception has nothing to hold on to"
else
  q21_res="$(strip_comments "$q21_file" | awk '
    function trim(s) { sub(/^[[:space:]]+/, "", s); sub(/[[:space:]]+$/, "", s); return s }
    {
      t = trim($0)
      if (t == "readonly property var languageOptions: AppSettings.languageOptions()") props++
      # Open a ComboBox block before counting this line s braces, so the
      # block is on the stack while its own lines are read.
      if ($0 ~ /(^|[^A-Za-z0-9_])ComboBox[[:space:]]*\{/) {
        sp++; cbstart[sp] = NR; cbdepth[sp] = depth; nblk++; blk[sp] = nblk
        models[nblk] = 0; modelok[nblk] = 0
      }
      if (sp > 0 && t ~ /^model[[:space:]]*:/) {
        models[blk[sp]]++
        if (t == "model: page.languageOptions") modelok[blk[sp]]++
      }
      if (t == "text: modelData.name") {
        hits++; hitline = NR; hitblk = (sp > 0 ? blk[sp] : 0)
      }
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}"); depth += n - m
      while (sp > 0 && depth <= cbdepth[sp]) sp--
    }
    END {
      printf "%d %d %d %d %d\n", hits + 0, hitline + 0, props + 0,
        (hitblk ? models[hitblk] : -1), (hitblk ? modelok[hitblk] : -1)
    }')"
  read -r q21_n q21_line q21_props q21_models q21_modelok <<EOF
$q21_res
EOF
  q21_key="$q21_rel:$q21_line: "
  q21_hitn=$(printf '%s\n' "$qml02_hits" | grep -cF "$q21_key")
  if [ "$q21_n" != "1" ]; then
    q21_bad "$q21_rel must have exactly one line \`text: modelData.name\` (found $q21_n); the exception is written for one line and does not stretch"
  elif [ "$q21_hitn" != "1" ]; then
    q21_bad "the \`text: modelData.name\` line in $q21_rel must be exactly one MIT-QML-02 hit (found $q21_hitn)"
  elif [ "$q21_models" = "-1" ]; then
    q21_bad "the \`text: modelData.name\` line in $q21_rel is not inside a ComboBox block"
  elif [ "$q21_models" != "1" ] || [ "$q21_modelok" != "1" ]; then
    q21_bad "the ComboBox holding \`text: modelData.name\` in $q21_rel must have exactly one \`model:\` line and it must be \`model: page.languageOptions\` (model lines: $q21_models, matching: $q21_modelok)"
  elif [ "$q21_props" != "1" ]; then
    q21_bad "$q21_rel must have exactly one line \`readonly property var languageOptions: AppSettings.languageOptions()\` (found $q21_props); a writable languageOptions could be reassigned under the exception"
  else
    qml02_hits="$(printf '%s\n' "$qml02_hits" | grep -vF "$q21_key")"
    echo "note: MIT-QML-21(a) -- one MIT-QML-02 hit excepted at $q21_rel:$q21_line (language endonyms)"
  fi
fi

# MIT-QML-21(f1): NO PLATFORM QML SHARES A TRANSLATION CONTEXT WITH THE APP.
# The app's own-context fallback answers every lookup in one of the app's
# contexts, and a platform translator could answer the app's (context,
# source) pairs. Both directions are closed by one rule over the SDK's QML
# tree (SDK_QML, already mandatory above): over every *.qml / *.js below it,
# comments stripped outside string literals,
#   - no file whose base name is a <context> of the English source catalogue
#     contains qsTr( or QT_TR_NOOP( (those take the file's base name as the
#     context), and
#   - no qsTranslate( / QT_TRANSLATE_NOOP( has an app context as its literal
#     first argument.
# Positive controls: the app contexts parsed from the catalogue are exactly
# 13, and at least one qsTrId( is found in the tree (so the walk read real
# platform QML, which is id-based).
echo "== MIT-QML-21(f1) platform QML vs the app's translation contexts =="
f1_ts="$root/translations/harbour-sailtoilet.ts"
if [ ! -f "$f1_ts" ]; then
  echo "FAIL: MIT-QML-21(f1) -- translations/harbour-sailtoilet.ts is missing; the app contexts cannot be read"
  fail=1
elif [ ! -d "$SDK_QML" ]; then
  echo "FAIL: MIT-QML-21(f1) -- SDK_QML ($SDK_QML) is not a directory; the platform QML cannot be checked"
  fail=1
else
  f1_py="$(cat <<'F1PY'
import os, re, sys
ts, sdk = sys.argv[1], sys.argv[2]
text = open(ts, encoding="utf-8").read()
ctxs = set(re.findall(r"<context>\s*<name>([^<]*)</name>", text))

def strip(src):
    out = []; i = 0; n = len(src)
    while i < n:
        c = src[i]
        if c in "\"'`":
            q = c; out.append(c); i += 1
            while i < n and src[i] != q:
                if src[i] == "\\" and i + 1 < n:
                    out.append(src[i]); i += 1
                out.append(src[i]); i += 1
            if i < n:
                out.append(src[i]); i += 1
        elif src.startswith("//", i):
            while i < n and src[i] != "\n":
                i += 1
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * src.count("\n", i, j)); i = j
        else:
            out.append(c); i += 1
    return "".join(out)

files = 0; trid = 0; bad = []
tr_re = re.compile(r"(?<![A-Za-z0-9_$.])(?:qsTr|QT_TR_NOOP)\s*\(")
tl_re = re.compile(r"(?<![A-Za-z0-9_$.])(?:qsTranslate|QT_TRANSLATE_NOOP)\s*\(\s*(\"([^\"\\]*)\"|'([^'\\]*)')")
id_re = re.compile(r"(?<![A-Za-z0-9_$.])qsTrId\s*\(")
for d, _, names in os.walk(sdk):
    for nm in sorted(names):
        if not (nm.endswith(".qml") or nm.endswith(".js")):
            continue
        p = os.path.join(d, nm)
        try:
            src = strip(open(p, encoding="utf-8", errors="replace").read())
        except OSError as e:
            print("UNREADABLE\t%s" % p); continue
        files += 1
        trid += len(id_re.findall(src))
        base = os.path.splitext(nm)[0]
        if base in ctxs:
            for m in tr_re.finditer(src):
                bad.append("%s:%d: qsTr/QT_TR_NOOP in a file named like app context %s"
                           % (os.path.relpath(p, sdk), src.count("\n", 0, m.start()) + 1, base))
        for m in tl_re.finditer(src):
            lit = m.group(2) if m.group(2) is not None else m.group(3)
            if lit in ctxs:
                bad.append("%s:%d: qsTranslate/QT_TRANSLATE_NOOP with app context %s"
                           % (os.path.relpath(p, sdk), src.count("\n", 0, m.start()) + 1, lit))
print("COUNTS\t%d\t%d\t%d" % (len(ctxs), files, trid))
for b in bad:
    print("HIT\t" + b)
F1PY
)"
  f1_out="$(python3 -c "$f1_py" "$f1_ts" "$SDK_QML" 2>&1)"; f1_rc=$?
  f1_counts="$(printf '%s\n' "$f1_out" | awk -F'\t' '$1=="COUNTS" { print $2, $3, $4 }')"
  read -r f1_nctx f1_nfiles f1_ntrid <<EOF
${f1_counts:-0 0 0}
EOF
  f1_hits="$(printf '%s\n' "$f1_out" | awk -F'\t' '$1=="HIT" || $1=="UNREADABLE" { print "      " $0 }')"
  if [ "$f1_rc" -ne 0 ] || [ -z "$f1_counts" ]; then
    echo "FAIL: MIT-QML-21(f1) -- the scan did not run to completion (exit $f1_rc):"
    printf '%s\n' "$f1_out" | sed 's|^|      |'
    fail=1
  elif [ -n "$f1_hits" ]; then
    echo "FAIL: MIT-QML-21(f1) -- platform QML under SDK_QML uses one of the app's translation contexts:"
    printf '%s\n' "$f1_hits"
    fail=1
  elif [ "$f1_nctx" -ne 13 ]; then
    echo "FAIL: MIT-QML-21(f1) positive control -- $f1_nctx app contexts parsed from translations/harbour-sailtoilet.ts, expected 13 (AppLanguage::ownContexts())"
    fail=1
  elif [ "$f1_ntrid" -lt 1 ]; then
    echo "FAIL: MIT-QML-21(f1) positive control -- no qsTrId( found in $f1_nfiles platform file(s) under SDK_QML; the walk did not read real platform QML"
    fail=1
  else
    echo "  note: MIT-QML-21(f1) -- $f1_nfiles platform QML/JS file(s) read, $f1_ntrid qsTrId( call(s); none uses one of the $f1_nctx app contexts"
  fi
fi

if [ -n "$qml02_hits" ]; then
  echo "FAIL: MIT-QML-02 -- record string bound to a component without textFormat"
  echo "$qml02_hits"
  fail=1
fi

# ---- MIT-QML-05 (rest): image sources are literals or integer tiles ---
echo "== MIT-QML-05 image sources =="
# MIT-QML-13(c) RAW SITE, chosen, and it is the site that MEASURES the
# MIT-QML-13(e) residual rather than describing it. strip_comments does not
# track string literals, so it truncates at the first "//", which inside an
# image URL ("image://theme/...") is the scheme separator -- it would blank
# out exactly the text being checked. That truncation is pinned as behaviour
# in tools/fixtures/strip_comments.fixture.expected, so the day the stripper
# learns about literals this site is one of the two the (b2) block tells you
# to re-examine. Whole-line // comments are filtered out instead.
qml05_hits=$(while IFS= read -r f; do
  grep -nE '(^|[^A-Za-z0-9_.])(source|icon\.source|iconSource)[[:space:]]*:' "$f" \
    | grep -vE ':[[:space:]]*//' \
    | grep -vE 'image://theme/|image://sailtoilet-tiles/|tileSource|:[[:space:]]*""' \
    | sed "s|^|${f#$root/}:|"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$qml05_hits" ]; then
  echo "FAIL: MIT-QML-05 -- an image source is neither a theme literal nor a tile id"
  echo "$qml05_hits"
  fail=1
fi

# ---- MIT-POS-01: the cover never touches positioning -----------------
#
# EXISTENCE FIRST (cycle 4; MIT-POS-01(c) as amended, MIT-QML-08(e),
# ARCHITECTURE §17.8.1(e) item 2). Until cycle 4 this grep and the AC-7.4
# one below were written `[ -d "$qml/cover" ] && grep …`, which is TRUE AND
# SILENT when the directory is missing: a restructuring that moved or
# renamed qml/cover/ would have retired MIT-POS-01's only grep with no gate
# saying anything. That is this project's recorded failure class
# (THREAT_MODEL §7.2, T-Q12, T-Q20). The directory test is replaced by a
# positive assertion that the cover exists, and both greps then run
# unconditionally. Verdict on the current tree is unchanged; only the
# negative case changes, from silent-pass to FAIL.
#
echo "== MIT-POS-01 cover holds no positioning reference =="
coverpage="$qml/cover/CoverPage.qml"
if [ ! -f "$coverpage" ]; then
  echo "FAIL: qml/cover/CoverPage.qml is missing -- every cover rule in this script is a"
  echo "      FAILURE, never a silent pass (MIT-POS-01(c), AC-7.4, US-12 / ADR-016)"
  fail=1
fi
# MIT-QML-09(a) (cycle 5): scoped to the CLOSURE of qml/cover/, not to the
# directory. Before BUG-08's import the two were the same set; they are not
# any more, and the directory form would have printed nothing for a cover
# that reached PositionService through a component.
h="$(closure_grep -F 'PositionService')"
if [ -n "$h" ]; then
  echo "FAIL: MIT-POS-01 -- the qml/cover/ CLOSURE references PositionService"
  echo "      (closure = $cover_closure)"
  printf '%s\n' "$h" | sed "s|^|  |"
  fail=1
fi

# ---- MIT-POL-05: no offline/download affordance ----------------------
# Scoped to qsTr() strings: AboutPage legitimately DISCLOSES that nothing is
# downloaded ahead of time and there is no offline map (MIT-PRV-01), so a
# blanket word search would fail on the very text the threat model wants.
echo "== MIT-POL-05 no download/offline-map affordance =="
pol05_hits=$(while IFS= read -r f; do
  strip_comments "$f" \
    | grep -nE 'qsTr\("[^"]*(Download|Save area|Save this area|Offline map|Download map)' \
    | sed "s|^|${f#$root/}:|"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$pol05_hits" ]; then
  echo "FAIL: MIT-POL-05 -- a UI string offers a download/offline-map action"
  echo "$pol05_hits"
  fail=1
fi

# ======================================================================
# CYCLE 2 gates
# ======================================================================

# ---- MIT-QML-06 / ADR-010 (BUG-03): EmptyState stacking --------------
# Silica's ViewPlaceholder creates a PulleyAnimationHint -- a MouseArea the
# size of the flickable viewport -- as a DYNAMIC child when it becomes
# enabled. Created after the declared children at the same z, it is painted
# later and therefore hit-tested first, so it swallowed the tap on every
# empty-state action button in the shipped 1.0.0. The fix is `z: 1` on the
# Button: public QtQuick API, no Silica-private property read.
echo "== MIT-QML-06 / ADR-010 EmptyState stacking =="
es="$qml/components/EmptyState.qml"
# Existence ASSERTED, never assumed. `if [ -f ]` alone is the silent-true
# shape AC-12.5a(4) names: move or rename this file and every rule below
# prints nothing, the suite exits 0, and BUG-03 (the unreachable empty-state
# action button) is silently re-opened. Found at stage 5, cycle 5.
if [ ! -f "$es" ]; then
  echo "FAIL: MIT-QML-06/ADR-010 -- $es is missing; every rule in this section would"
  echo "      pass vacuously. A gate that passes when it can see nothing is the exact failure"
  echo "      AC-12.5a(4) was written against."
  fail=1
fi
if [ -f "$es" ]; then
  z_lines="$(strip_comments "$es" | grep -nE '^[[:space:]]*z[[:space:]]*:' || true)"
  if [ -z "$z_lines" ]; then
    echo "FAIL: MIT-QML-06/ADR-010 -- the 'z: 1' line has left EmptyState.qml; every"
    echo "      empty-state action button is unreachable again (BUG-03). See ADR-010."
    fail=1
  elif [ "$(printf '%s\n' "$z_lines" | grep -cvE '^[0-9]+:[[:space:]]*z[[:space:]]*:[[:space:]]*1[[:space:]]*$')" -ne 0 ]; then
    echo "FAIL: MIT-QML-06 -- z in EmptyState.qml must be the literal 1, nothing else"
    printf '%s\n' "$z_lines" | sed 's|^|  EmptyState.qml:|'
    fail=1
  fi
  # MIT-QML-06/FR-16's Silica-private clause USED TO BE HERE, as
  # `\._[a-zA-Z]` over this ONE FILE. CYCLE 8 REPLACED IT (change-set row 27;
  # AC-15.42; THREAT_MODEL §7.18.12 RULING 11) with the three-limb, DERIVED,
  # TREE-WIDE rule at the end of this script: a Silica-private NAME SET read
  # from the sysroot, a BINDING limb that does not consult the name set at all,
  # and a SHADOW limb. The rule that stood here could not see `_screenMargin: 0`
  # written into any file but this one, and §74.6 measured exactly that
  # evasion passing every gate in this repository. IT IS DELETED HERE RATHER
  # THAN LEFT BESIDE ITS REPLACEMENT; the DIFFERENTIAL between the two is
  # measured file by file on every run and pinned at zero (MIT-QML-17(b)).
  # The `z: 1` clause above is untouched -- it is ADR-010's stacking rule, not
  # the private-member rule, and only the second one moved.
fi
# actionText lands in a Button label with no textFormat: extends MIT-QML-02.
es_bind=$(while IFS= read -r f; do
  strip_comments "$f" | awk -v file="${f#$root/}" '
    /EmptyState[[:space:]]*\{/ { depth = 1; next }
    depth > 0 {
      if ($0 ~ /^[[:space:]]*(text|hintText|actionText)[[:space:]]*:/ &&
          $0 ~ /(record\.|model\.|ToiletModel\.get)/)
        printf "%s:%d: %s\n", file, NR, $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) depth = 0
    }'
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$es_bind" ]; then
  echo "FAIL: MIT-QML-06 -- an EmptyState text/hintText/actionText is bound to record data"
  echo "$es_bind"
  fail=1
fi

# ---- MIT-POS-03 / ADR-008: PositionDemand is the sole demand holder ---
echo "== MIT-POS-03 PositionDemand sole demand holder =="
pd_hits=$(while IFS= read -r f; do
  strip_comments "$f" | grep -nE 'PositionService\.(acquire|release)[[:space:]]*\(' \
    | sed "s|^|${f#$root/}:|"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
pd_foreign="$(printf '%s\n' "$pd_hits" | grep -v '^qml/components/PositionDemand.qml:' | grep -v '^$' || true)"
if [ -n "$pd_foreign" ]; then
  echo "FAIL: MIT-POS-03 -- PositionService.acquire/release outside PositionDemand.qml"
  echo "$pd_foreign" | sed 's|^|  |'
  fail=1
fi
# Runs unconditionally behind the MIT-POS-01 existence assertion above; see
# the note there for why the `[ -d "$qml/cover" ] &&` prefix was removed.
# MIT-QML-09(a) (cycle 5): scoped to the CLOSURE, not the directory.
h="$(closure_grep -F 'PositionDemand')"
if [ -n "$h" ]; then
  echo "FAIL: AC-7.4 -- the qml/cover/ CLOSURE declares or names a PositionDemand;"
  echo "      the cover starts no positioning (closure = $cover_closure)"
  printf '%s\n' "$h" | sed "s|^|  |"
  fail=1
fi
for p in MainPage DetailPage MapPage; do
  f="$qml/pages/$p.qml"
  [ -f "$f" ] || continue
  n="$(strip_comments "$f" | grep -cE 'PositionDemand[[:space:]]*[{]' || true)"
  if [ "$n" -ne 1 ]; then
    echo "FAIL: MIT-POS-03 -- $p.qml declares $n PositionDemand blocks, exactly 1 is required"
    fail=1
  fi
done
# `active` may be bound to page status and nothing else: the application
# state gate belongs to PositionService::reconcile() alone (MIT-POS-01).
pd_active=$(while IFS= read -r f; do
  strip_comments "$f" | awk -v file="${f#$root/}" '
    /PositionDemand[[:space:]]*\{/ { depth = 1; blk = 1 }
    blk > 0 {
      if ($0 ~ /active[[:space:]]*:/ &&
          ($0 ~ /Qt\.application/ || $0 ~ /visible/ || $0 ~ /active[[:space:]]*:[[:space:]]*true[[:space:]]*$/ ||
           $0 !~ /PageStatus\./))
        printf "%s:%d: %s\n", file, NR, $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) { depth = 0; blk = 0 }
    }'
done < <(find "$qml/pages" -name '*.qml' 2>/dev/null) 2>/dev/null)
if [ -n "$pd_active" ]; then
  echo "FAIL: MIT-POS-03 -- a PositionDemand 'active' binding references something other than page status"
  echo "$pd_active"
  fail=1
fi

# ---- MIT-LOG-03(f): QML console output ships -------------------------
# QT_NO_DEBUG_OUTPUT does NOT remove QML console.*: those statements would
# run in the shipped Release build.
echo "== MIT-LOG-03(f) no console output in QML =="
console_hits=$(while IFS= read -r f; do
  strip_comments "$f" | grep -nE 'console\.(log|debug|info|warn|error)' \
    | sed "s|^|${f#$root/}:|"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
console_foreign="$(printf '%s\n' "$console_hits" | grep -v '^qml/components/MapView.qml:' | grep -v '^$' || true)"
if [ -n "$console_foreign" ]; then
  echo "FAIL: MIT-LOG-03(f) -- console.* in QML ships in Release (QT_NO_DEBUG_OUTPUT does not remove it)"
  echo "$console_foreign" | sed 's|^|  |'
  fail=1
fi
if [ -f "$qml/components/MapView.qml" ]; then
  if ! strip_comments "$qml/components/MapView.qml" | grep -qE 'debugLog[[:space:]]*:[[:space:]]*false'; then
    echo "FAIL: MIT-LOG-03(f) -- MapView.qml debugLog must stay the literal false"
    fail=1
  fi
fi

# ======================================================================
# CYCLE 3 gates (ADR-012)
# ======================================================================

# Prints every comment-stripped line of the top-level blocks in $1 whose
# opening line matches the extended regex $2, prefixed with the ORIGINAL
# line number (strip_comments is line-preserving, so NR is the source line).
# ONE PROGRAM, TWO FEEDS. block_body() reads a FILE through strip_comments();
# block_body_of() reads TEXT a caller has already prepared -- the MIT-QML-15(c)
# clause hands it a literal-aware read of MapPage.qml, because a `z:` sitting
# after an "image://..." string is invisible to strip_comments(). A second copy
# of the delimiter is how the two would drift, so there is only one.
block_body_of() {
  printf '%s\n' "$1" | awk -v re="$2" '
    depth == 0 && $0 ~ re {
      print NR ": " $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth = n - m
      if (depth < 0) depth = 0
      next
    }
    depth > 0 {
      print NR ": " $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) depth = 0
    }'
}
block_body() { block_body_of "$(strip_comments "$1")" "$2"; }

# ---- MIT-POL-09 / ADR-012: one manual action, one affordance, one decider
#
# (a) Every QML control whose handler reaches ToiletSearch.setManualCentre()
#     or ToiletSearch.refresh() mirrors `busy` with enabled: !ToiletSearch.busy.
#     This adds NO decider -- QueryPolicy::decideManual already returns None
#     while busy -- it stops the UI appearing to accept a tap whose only
#     effects would be a persisted centre move and a cache repaint with no
#     search (T-Q14). Controls reaching followDevice() are NOT gated: that
#     call is idempotent and is the automatic path back.
#
#     ONE carve-out, verified positively rather than skipped: MainPage.qml's
#     combined Refresh/Cancel MenuItem (FR-04). While busy that item IS the
#     Cancel control, so `enabled: !ToiletSearch.busy` would destroy the
#     cancel path. Its safety property is structural and stronger: the
#     handler branches on ToiletSearch.busy and calls ToiletSearch.cancel()
#     in the busy arm, so the refresh() call is unreachable while busy. The
#     gate therefore REQUIRES that block to contain both ToiletSearch.busy
#     and ToiletSearch.cancel(), so the exemption cannot rot into a plain
#     unguarded refresh().
#
# (b) No QML-side rate logic on any path to a manual query: no Timer,
#     pressAndHold, autoRepeat, callLater or JS timeout. A QML-side debounce
#     would be a second decider and is forbidden.
echo "== MIT-POL-09 / ADR-012 manual-query controls mirror busy =="
pol09_out=$(while IFS= read -r f; do
  strip_comments "$f" | awk -v file="${f#$root/}" '
    function emit(   needs) {
      needs = (body ~ /ToiletSearch\.setManualCentre\(/ || body ~ /ToiletSearch\.refresh\(\)/)
      if (!needs) return
      if (body ~ /ToiletSearch\.cancel\(\)/) {
        # The FR-04 combined Refresh/Cancel item. Its exemption from
        # `enabled: !ToiletSearch.busy` rests ENTIRELY on the handler
        # branching so that refresh() is unreachable while busy, so the gate
        # asserts THAT SHAPE, not merely that the words "busy" and "cancel()"
        # both occur in the block. The weaker test passed a handler that
        # called cancel() and refresh() unconditionally, because that item has
        # `enabled:` and `text:` bindings mention ToiletSearch.busy on their
        # own account -- i.e. it could not detect the one rot it existed to
        # prevent (stage-5, cycle 3).
        flat = body
        gsub(/[[:space:]]+/, " ", flat)
        if (flat ~ /if \( *ToiletSearch\.busy *\) *\{? *ToiletSearch\.cancel\(\) *;? *\}? *else *\{? *ToiletSearch\.refresh\(\) *;? *\}?/)
          printf "CARVEOUT %s:%d\n", file, start
        else
          printf "BAD %s:%d: the FR-04 Refresh/Cancel block does not have the exact branch `if (ToiletSearch.busy) ToiletSearch.cancel() else ToiletSearch.refresh()` -- refresh() is no longer provably unreachable while busy, so the MIT-POL-09(a) exemption no longer holds\n", file, start
        return
      }
      if (body !~ /enabled[[:space:]]*:[^\n]*![[:space:]]*ToiletSearch\.busy/)
        printf "BAD %s:%d: a Button/MenuItem reaching setManualCentre()/refresh() has no enabled: !ToiletSearch.busy in the same block (MIT-POL-09(a))\n", file, start
    }
    depth == 0 && $0 ~ /(^|[^A-Za-z0-9_])(Button|MenuItem)[[:space:]]*\{/ {
      start = NR; body = $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth = n - m
      if (depth <= 0) { depth = 0; emit() }
      next
    }
    depth > 0 {
      body = body "\n" $0
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) { depth = 0; emit() }
    }'
done < <(find "$qml" -name '*.qml') 2>/dev/null)
pol09_bad="$(printf '%s\n' "$pol09_out" | grep '^BAD ' || true)"
if [ -n "$pol09_bad" ]; then
  echo "FAIL: MIT-POL-09(a) -- an ungated manual-query control"
  printf '%s\n' "$pol09_bad" | sed 's|^BAD |  |'
  fail=1
fi
# The carve-out is named and counted: exactly one, and only in MainPage.qml.
pol09_carve="$(printf '%s\n' "$pol09_out" | grep '^CARVEOUT ' || true)"
pol09_n="$(printf '%s\n' "$pol09_carve" | grep -c '^CARVEOUT ' || true)"
if [ "$pol09_n" -ne 1 ]; then
  echo "FAIL: MIT-POL-09(a) -- expected exactly 1 Refresh/Cancel carve-out block, found $pol09_n"
  printf '%s\n' "$pol09_carve" | sed 's|^CARVEOUT |  |'
  fail=1
elif ! printf '%s\n' "$pol09_carve" | grep -q '^CARVEOUT qml/pages/MainPage.qml:'; then
  echo "FAIL: MIT-POL-09(a) -- the Refresh/Cancel carve-out is not in qml/pages/MainPage.qml"
  printf '%s\n' "$pol09_carve" | sed 's|^CARVEOUT |  |'
  fail=1
fi

# (b) No QML-side rate logic anywhere a manual query can be reached from.
#     Scoped to the WHOLE qml/ tree, not just pages/: a pressAndHold on a
#     MouseArea inside any component reaches ToiletSearch just as well, and
#     the narrower pages-plus-RadiusHeader list was exact only by accident
#     (stage-5, cycle 3 -- proven by a synthetic handler in MapControls.qml).
pol09b_files="$(find "$qml" -name '*.qml' 2>/dev/null)"
pol09b_hits=$(while IFS= read -r f; do
  [ -n "$f" ] || continue
  strip_comments "$f" | grep -nE '[Pp]ressAndHold|[Aa]utoRepeat|[Cc]allLater' | sed "s|^|${f#$root/}:|"
done < <(printf '%s\n' "$pol09b_files") 2>/dev/null)
if [ -n "$pol09b_hits" ]; then
  echo "FAIL: MIT-POL-09(b) -- QML-side repeat/hold/defer logic in qml/ (a second decider)"
  echo "$pol09b_hits" | sed 's|^|  |'
  fail=1
fi
for rel in pages/MapPage.qml pages/MainPage.qml components/RadiusHeader.qml; do
  f="$qml/$rel"
  [ -f "$f" ] || continue
  n="$(strip_comments "$f" | grep -cE '(^|[^A-Za-z0-9_])Timer[[:space:]]*[{]' || true)"
  if [ "$n" -ne 0 ]; then
    echo "FAIL: MIT-POL-09(b) -- $rel declares $n Timer block(s); QML-side rate logic is forbidden"
    fail=1
  fi
done

# ---- MIT-QML-07 / ADR-012: the map surface's stacking is stated ------
# The ODbL attribution is a legal release blocker (CON-04), so it is the
# structurally topmost item rather than something re-checked per font scale.
echo "== MIT-QML-07 / ADR-012 map surface stacking =="
mp="$qml/pages/MapPage.qml"
if [ -f "$mp" ]; then
  # (a) z: lines are exactly the set {1, 2, 3}, one each, nothing else.
  z_vals="$(strip_comments "$mp" | grep -oE '^[[:space:]]*z[[:space:]]*:[[:space:]]*[^[:space:]]+' \
            | sed 's/.*:[[:space:]]*//' | sort)"
  if [ "$z_vals" != "$(printf '1\n2\n3')" ]; then
    echo "FAIL: MIT-QML-07(a) -- MapPage.qml z: lines must be exactly 1, 2 and 3, one each; found:"
    printf '%s\n' "$z_vals" | sed 's|^|  z: |'
    fail=1
  fi
  # ... and the 3 is the AttributionLabel's (structurally topmost).
  if ! block_body "$mp" '(^|[^A-Za-z0-9_])AttributionLabel[[:space:]]*[{]' \
       | grep -qE '^[0-9]+:[[:space:]]*z[[:space:]]*:[[:space:]]*3[[:space:]]*$'; then
    echo "FAIL: MIT-QML-07(a) -- the AttributionLabel block in MapPage.qml does not carry z: 3"
    fail=1
  fi
  # (b) WAS `\._[a-z]` over this one file. CYCLE 8 REPLACED IT (change-set
  #     row 27; AC-15.42; RULING 11) with the three-limb derived tree-wide rule
  #     at the end of this script. It could NOT simply be widened in place:
  #     applying THIS pattern tree-wide FAILS ON CORRECT FILES -- the app
  #     legitimately reads its OWN _ members (`root._tileSize` in
  #     qml/components/MapTileGrid.qml, which MIT-QML-12's derived closure
  #     contains), and the replacement block prints, on every run, how many
  #     lines this pattern WOULD have matched tree-wide, so that claim stays a
  #     measurement rather than a remark. DELETED HERE, not left beside its
  #     replacement; the differential is pinned at zero (MIT-QML-17(b)).
  # (c) bottom-edge exclusivity: MapControls (right) and AttributionLabel
  #     (left) only; pulleyHost is anchored top/left/right.
  nb="$(strip_comments "$mp" | grep -cE 'bottom:[[:space:]]*parent\.bottom' || true)"
  if [ "$nb" -ne 2 ]; then
    echo "FAIL: MIT-QML-07(c) -- 'bottom: parent.bottom' appears $nb time(s) in MapPage.qml, exactly 2 required"
    fail=1
  fi
  if block_body "$mp" '(^|[^A-Za-z0-9_])SilicaFlickable[[:space:]]*[{]' \
     | grep -qE 'bottom:[[:space:]]*parent\.bottom'; then
    echo "FAIL: MIT-QML-07(c) -- pulleyHost is anchored to the page's bottom edge; it must be top/left/right only"
    fail=1
  fi
  # (d) the attribution is unconditional and non-dismissible.
  att_cond="$(block_body "$mp" '(^|[^A-Za-z0-9_])AttributionLabel[[:space:]]*[{]' \
              | grep -nE '(visible|opacity)[[:space:]]*:' || true)"
  if [ -n "$att_cond" ]; then
    echo "FAIL: MIT-QML-07(d) -- the AttributionLabel block in MapPage.qml binds visible/opacity"
    printf '%s\n' "$att_cond" | sed 's|^|  |'
    fail=1
  fi
fi
# (e) the input footprint is the stated set (NFR-16, AC-4.2, NG-14):
#     marker taps only, and no tap-to-coordinate MouseArea anywhere.
#
# MIT-QML-12 / AC-14.30 (cycle 7, T-Q29): THE CLOSURE IS DERIVED, NOT
# HAND-MAINTAINED.
#
# WHAT WAS HERE. Three hard-coded check_ma calls -- `pages/MapPage.qml 0`,
# `components/MapView.qml 0`, `components/MapMarkerLayer.qml 1` -- a closure
# LAST DERIVED BY HAND IN CYCLE 3 and never re-derived since. The property it
# was written to state is about the map SURFACE, and a surface is a file plus
# everything it instantiates, transitively. A FILE-SCOPED LIST CANNOT STATE
# THAT PROPERTY AT ALL: a component that enters the surface's reachable set
# brings its MouseAreas with it, and a list of three file names never
# notices. SettingsPage's cycle-6 import edge into qml/components/ is the
# proof that the graph moves without anybody touching the list -- an
# asymmetry nobody wrote down is how this closure survived three cycles.
#
# WHAT IS HERE NOW. The scope is READ from the FR-27 gate's own edge output
# (the FCLOSURE record, walked over the same repo_types graph the CLOSURE
# records and closure_grep() already use), and the rule is asserted over the
# DERIVED set. Nothing below names a file except the ONE expected result --
# the single permitted MouseArea and where it lives -- which is the
# MIT-QML-09(b) idiom: derived on the left, required on the right.
#
# THIS IS STRICTLY WIDER THAN WHAT IT REPLACES, NOT A SWAP. Today's derived
# set is nine files and contains all three the hand list named, so every
# assertion the hand list made is implied; the six it did not name
# (AttributionLabel, MapControls, MapTileGrid, PositionDemand,
# SearchOutcomeNote, TopCutoutInset) were unchecked until now. The dead hand
# list is DELETED rather than left beside its replacement.
#
# NOT AN EXCEPTIONS LIST, AND THERE MAY NOT BE ONE (MIT-QML-08(h1)). If a
# genuinely reachable component ever needs a MouseArea, the expected set
# below changes in one visible line with a reason, argued by whoever proposes
# it -- it is never annotated around.
q12_root="qml/pages/MapPage.qml"
q12_expect="qml/components/MapMarkerLayer.qml=1"
if [ ! -s "$fr27_edges" ]; then
  echo "FAIL: MIT-QML-12/AC-14.30 -- the FR-27 gate produced no edge output, so the map surface's"
  echo "      reachable set cannot be derived and MIT-QML-07(e) cannot be stated. An unresolvable"
  echo "      closure is a FAIL, never a skip (MIT-QML-08(e))."
  fail=1
else
  q12_closure="$(awk -F'\t' -v r="$q12_root" '$1=="FCLOSURE" && $2==r { print $3 }' "$fr27_edges")"
  q12_n="$(printf '%s\n' "$q12_closure" | tr ' ' '\n' | grep -c . || true)"
  # EXISTENCE FIRST (MIT-QML-08(e)): a closure that came back empty, or that
  # came back as the root file alone, means the instantiation graph produced
  # no edges -- and every zero-count below would then pass by scanning one
  # file. That is the vacuous pass the derivation exists to prevent, so it is
  # a FAIL with the number printed, not a silent narrowing.
  if [ "$q12_n" -lt 2 ]; then
    echo "FAIL: MIT-QML-12/AC-14.30 -- the derived closure of $q12_root is $q12_n file(s). A surface that"
    echo "      instantiates nothing means the FR-27 instantiation graph has drifted to empty, and"
    echo "      MIT-QML-07(e) would then be asserted over one file instead of the whole surface."
    echo "      Derived set: ${q12_closure:-(none)}"
    fail=1
  elif ! printf '%s\n' "$q12_closure" | tr ' ' '\n' | grep -qxF "$q12_root"; then
    echo "FAIL: MIT-QML-12/AC-14.30 -- the derived closure of $q12_root does not contain its own root."
    echo "      Derived set: $q12_closure"
    fail=1
  else
    q12_found=""
    for q12_rel in $q12_closure; do
      q12_f="$root/$q12_rel"
      if [ ! -f "$q12_f" ] || [ ! -r "$q12_f" ]; then
        echo "FAIL: MIT-QML-12/AC-14.30 -- $q12_rel is in the derived closure of $q12_root but is missing"
        echo "      or unreadable; a file this rule cannot read is a FAIL, never a skip (MIT-QML-08(e))."
        fail=1
        continue
      fi
      q12_c="$(strip_comments "$q12_f" | grep -cE '(^|[^A-Za-z0-9_])MouseArea[[:space:]]*[{]' || true)"
      [ "$q12_c" -gt 0 ] && q12_found="$q12_found $q12_rel=$q12_c"
    done
    q12_found="${q12_found# }"
    if [ "$q12_found" != "$q12_expect" ]; then
      echo "FAIL: MIT-QML-07(e)/MIT-QML-12 -- the map surface's input footprint is not the stated set"
      echo "      (NFR-16, AC-4.2, NG-14: marker taps only, and no tap-to-coordinate MouseArea anywhere)."
      echo "      The scope is DERIVED from the FR-27 instantiation graph, so a component that enters the"
      echo "      surface's reachable set brings its MouseAreas into this rule whether or not anybody"
      echo "      edited a list. Required: $q12_expect"
      echo "      Found:    ${q12_found:-(none)}"
      echo "      Derived closure of $q12_root ($q12_n file(s)): $q12_closure"
      fail=1
    elif [ "$fail" -eq 0 ]; then
      echo "  note: MIT-QML-12/AC-14.30 -- MIT-QML-07(e) asserted over the DERIVED closure of $q12_root"
      echo "        ($q12_n file(s), was a hand list of 3 last re-derived in cycle 3): $q12_closure"
      echo "        MouseArea sites in that closure: $q12_found"
    fi
  fi
fi
unset q12_root q12_expect q12_closure q12_n q12_found q12_rel q12_f q12_c

# ---- FR-21 / ADR-012: the persisted manual mode has a visible exit ----
# Manual centre mode is written to search/lastCentreManual and restored on
# every launch, so it must be indicated AND exitable from a screen reached
# at launch. Three visible callers, no more and no fewer: the map band
# button, the map pulley item, and the MainPage RadiusHeader row.
echo "== FR-21 / ADR-012 manual-centre exit =="
fd_hits=$(while IFS= read -r f; do
  strip_comments "$f" | grep -cE 'ToiletSearch\.followDevice\(\)' \
    | sed "s|^|${f#$root/} |"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
fd_total="$(printf '%s\n' "$fd_hits" | awk '{s += $2} END {print s + 0}')"
fd_map="$(printf '%s\n' "$fd_hits" | awk '$1 == "qml/pages/MapPage.qml" {print $2 + 0}')"
fd_main="$(printf '%s\n' "$fd_hits" | awk '$1 == "qml/pages/MainPage.qml" {print $2 + 0}')"
if [ "$fd_total" != "3" ] || [ "${fd_map:-0}" != "2" ] || [ "${fd_main:-0}" != "1" ]; then
  echo "FAIL: FR-21 -- ToiletSearch.followDevice() must appear exactly 3 times in qml/"
  echo "      (2 in MapPage.qml, 1 in MainPage.qml); found total=$fd_total map=${fd_map:-0} main=${fd_main:-0}"
  fail=1
fi
for rel in components/RadiusHeader.qml pages/MainPage.qml; do
  f="$qml/$rel"
    # MainPage carries it as the handler name onFollowDeviceRequested.
  if [ ! -f "$f" ] || ! strip_comments "$f" | grep -qE '[Ff]ollowDeviceRequested'; then
    echo "FAIL: FR-21 -- 'followDeviceRequested' is absent from $rel; the launch-screen exit is gone"
    fail=1
  fi
done

# ======================================================================
# CYCLE 4 gates (BUG-07 / ADR-014, US-11 / ADR-015, US-12 / ADR-016)
#
# ARCHITECTURE.md §17.8.1 is the ONE reconciled gate list for cycle 4; it
# supersedes the gate cells of the §17.8 traceability table. Every rule
# below is a POSITIVE COUNT with an exact expected value, printed with the
# actual value on failure (MIT-QML-08). A rule that can be satisfied by the
# ABSENCE of the thing it checks is this project's recorded failure class
# (THREAT_MODEL §7.2, T-Q12, T-Q20) and is not acceptable here -- which is
# also why the two pre-existing `[ -d "$qml/cover" ] &&` cover greps were
# restructured above rather than carried (§17.8.1(e) item 2).
# ======================================================================

# Small helpers so every cycle-4 rule reads as "actual vs expected".
c4_count_re() { strip_comments "$1" | grep -cE "$2" 2>/dev/null || true; }
c4_count_fx() { strip_comments "$1" | grep -Fc -- "$2" 2>/dev/null || true; }
c4_expect() {
  # $1 = actual, $2 = expected, $3 = failure message
  if [ "${1:-x}" != "$2" ]; then
    echo "FAIL: $3 -- expected $2, found ${1:-<none>}"
    fail=1
  fi
}

# THE SECOND BLOCK LOCATOR THAT USED TO LIVE HERE IS GONE (cycle-6 stage-5
# ROUND 3, AC-13.48 MUST NOT 2). c4_block_by_id() found an element by its
# `id:`, and it was called exactly once -- for RadiusHeader's manualColumn --
# while the MapPage arm of the SAME rule re-implemented the same walk inline.
# TWO LOCATORS WHERE THE CRITERION REQUIRES ONE RULE FOR BOTH SURFACES, and
# an id cannot be that one rule: RadiusHeader's indicator has no id, and an
# identifier is a thing no user can see, so a rule scoped to one is scoped to
# something other than the defect. Both are replaced by the single
# guard-derived census in the US-14 section below, which runs the same awk
# over every .qml in the tree with no per-file branch at all.

# ---- (a) AC-11.2 / AC-11.2a / AC-11.29: the cutout rule, expressed ONCE
#
# The defect BUG-07 fixes existed in three places precisely because the rule
# had never been stated once. `Screen.topCutout` may therefore be named in
# EXACTLY TWO files, BOTH REQUIRED PRESENT:
#
#   qml/components/TopCutoutInset.qml  -- the FR-22 rule (exactly 1 line)
#   qml/harbour-sailtoilet.qml         -- the pre-existing v1.2.0 landscape
#                                         bezel paint (exactly 2 lines)
#
# Requiring both to be present is what stops the gate passing on a tree
# where the rule file was never written, or where the bezel binding was
# deleted or "folded into" the rule. The bezel is a z:-1 screen-coordinate
# paint in LANDSCAPE; the rule is a PORTRAIT content inset. Same platform
# API, different accommodation -- they are deliberately not unified
# (AC-11.2a, ARCHITECTURE §17.0 item 1, §30.6).
echo "== FR-22 / ADR-014 / AC-11.2a the cutout rule is expressed once =="
tci="$qml/components/TopCutoutInset.qml"
boot="$qml/harbour-sailtoilet.qml"

cut_files="$(while IFS= read -r f; do
  if strip_comments "$f" | grep -Fq 'Screen.topCutout'; then
    echo "${f#$root/}"
  fi
done < <(find "$qml" -name '*.qml') | sort)"
cut_expected="$(printf 'qml/components/TopCutoutInset.qml\nqml/harbour-sailtoilet.qml')"
if [ "$cut_files" != "$cut_expected" ]; then
  echo "FAIL: AC-11.2/AC-11.2a -- 'Screen.topCutout' must be named in exactly two files,"
  echo "      both present: qml/components/TopCutoutInset.qml and qml/harbour-sailtoilet.qml"
  echo "      found:"
  if [ -n "$cut_files" ]; then printf '%s\n' "$cut_files" | sed 's|^|        |'; else echo "        <none>"; fi
  fail=1
fi
if [ -f "$tci" ]; then
  c4_expect "$(c4_count_fx "$tci" 'Screen.topCutout')" 1 \
    "AC-11.29 -- TopCutoutInset.qml must name Screen.topCutout on exactly one line (the rule, once)"
else
  echo "FAIL: AC-11.29 -- qml/components/TopCutoutInset.qml is missing; the shared cutout rule does not exist"
  fail=1
fi
if [ -f "$boot" ]; then
  c4_expect "$(c4_count_fx "$boot" 'Screen.topCutout')" 2 \
    "AC-11.2a -- harbour-sailtoilet.qml must name Screen.topCutout on exactly two lines (the pre-existing landscape bezel binding)"
else
  echo "FAIL: AC-11.2a -- qml/harbour-sailtoilet.qml is missing"
  fail=1
fi

# A live BINDING, never a one-shot read: Screen.cutoutsChanged exists
# (plugins.qmltypes:1701), so a value captured once in Component.onCompleted
# would silently stop tracking.
c4_oc=$(while IFS= read -r f; do
  block_body "$f" 'Component\.onCompleted' 2>/dev/null \
    | grep -F 'Screen.topCutout' | sed "s|^|${f#$root/}:|"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$c4_oc" ]; then
  echo "FAIL: AC-11.2 -- Screen.topCutout is read inside a Component.onCompleted block;"
  echo "      the rule must be a live binding (Screen.cutoutsChanged exists)"
  printf '%s\n' "$c4_oc" | sed 's|^|  |'
  fail=1
fi

# AC-11.2: no magic-number offset. The accommodation term is exactly
# Screen.topCutout.height and nothing arithmetic is done to it on the line
# that names it.
#
# DEVIATION FROM ARCHITECTURE §17.1 clause 4, deliberate and recorded here.
# §17.1 clause 4 says "no line naming it also contains a numeric literal".
# Taken literally that fails the build on BOTH files the same section
# requires to exist: the bezel binding clause 3 PINS is
# `visible: Screen.topCutout.height > 0` (harbour-sailtoilet.qml:37), and
# the rule §17.1 dictates verbatim ends `? Screen.topCutout.height : 0`.
# Neither zero is an offset -- one is a presence test, the other the
# no-cutout branch. So the clause is implemented as what AC-11.2 actually
# forbids, a MAGIC-NUMBER OFFSET: a numeric literal ARITHMETICALLY combined
# with the term. `+ 12`, `* 2` and `- 8` all fail; `> 0` and `: 0` do not.
# This is the same class of error §17.0 item 1 caught in clause 1 -- a gate
# written to a claim about the tree that the tree does not satisfy -- three
# clauses further down.
c4_magic=$(while IFS= read -r f; do
  strip_comments "$f" | grep -Fn 'Screen.topCutout' \
    | sed 's/^[0-9]*://' \
    | grep -E '([-+*/][[:space:]]*[0-9])|([0-9][[:space:]]*[-+*/])' \
    | sed "s|^|${f#$root/}: |"
done < <(find "$qml" -name '*.qml') 2>/dev/null)
if [ -n "$c4_magic" ]; then
  echo "FAIL: AC-11.2 -- a numeric literal is arithmetically combined with Screen.topCutout on"
  echo "      these lines (magic-number offset). The accommodation term is exactly"
  echo "      Screen.topCutout.height; a '> 0' presence test or a ': 0' fallback is not an offset."
  printf '%s\n' "$c4_magic" | sed 's|^|  |'
  fail=1
fi

# ---- (b) AC-11.1/-11.3/-11.4a/-11.6/-11.8/-11.30: the rule is CONSUMED --
#
# §17.8.1(b). The v1.6.1 wording of two of these ("the height: line ends in
# + topInset.height"; "every StatusBanner { block binds page:") passed
# VACUOUSLY -- the first if the height: line was deleted, the second with
# zero banners. Both are positive counts here.
echo "== FR-22 / ADR-014 the cutout rule is consumed at all three sites =="
mp4="$qml/pages/MapPage.qml"
sb4="$qml/components/StatusBanner.qml"

# EXISTENCE FIRST -- stage-5 addition, the MIT-QML-08(e) idiom applied to the
# two files this section reads. Every clause below is guarded by `[ -f ... ]`,
# so without these assertions deleting StatusBanner.qml (a component BOTH
# pages instantiate) silently skipped its clauses and the script still exited
# 0. Proven by mutation at stage 5. MapPage.qml is separately asserted in the
# US-11 section, but not before this one runs, so it is asserted here too.
for _f in "$mp4" "$sb4" "$tci" "$qml/components/FactBadge.qml"; do
  if [ ! -f "$_f" ]; then
    echo "FAIL: ${_f#$root/} is missing -- every cycle-4 rule that reads it is a FAILURE,"
    echo "      never a silent pass (AC-11.29, MIT-QML-08(e))"
    fail=1
  fi
done

# 1. Exactly one TopCutoutInset declaration in each of the two consumers,
#    and none anywhere else (the rule is inherited, never re-derived).
while IFS= read -r f; do
  rel="${f#$root/}"
  n="$(c4_count_re "$f" '(^|[^A-Za-z0-9_])TopCutoutInset[[:space:]]*\{')"
  case "$rel" in
    qml/pages/MapPage.qml|qml/components/StatusBanner.qml) want=1 ;;
    *) want=0 ;;
  esac
  c4_expect "$n" "$want" "AC-11.29 -- $rel declares $n 'TopCutoutInset {' block(s)"
done < <(find "$qml" -name '*.qml' | sort)

# 2. The map header band grew by the term (it did not MOVE: pulleyHost stays
#    at y = 0, so PullDownMenu's own cutout accommodation lands exactly once
#    -- AC-11.6).
if [ -f "$mp4" ]; then
  mp_h="$(block_body "$mp4" '(^|[^A-Za-z0-9_])SilicaFlickable[[:space:]]*[{]' \
          | grep -E '^[0-9]+:[[:space:]]*height[[:space:]]*:' || true)"
  mp_hn="$(printf '%s\n' "$mp_h" | grep -c '^[0-9]' || true)"
  c4_expect "$mp_hn" 1 "AC-11.1 -- the pulleyHost block has $mp_hn anchored 'height:' line(s) in MapPage.qml"
  if [ "$mp_hn" = "1" ] && ! printf '%s\n' "$mp_h" | grep -qE '\+[[:space:]]*topInset\.height[[:space:]]*$'; then
    echo "FAIL: AC-11.1 -- the map header band's height does not end in '+ topInset.height'; the band"
    echo "      does not clear the display cutout (BUG-07). Found:"
    printf '%s\n' "$mp_h" | sed 's|^|  MapPage.qml:|'
    fail=1
  fi
  # The content is centred in the region BELOW the cutout, at both sites in
  # the band. US-11 HAS SHIPPED and the sentence here used to say "when US-11
  # ships": the band holds ONE control -- the "Search here" Button, inside
  # buttonRow -- and the AC-11.18a mode-indicator Label beside it. The
  # header's "Use my position" Button was REMOVED by US-11; a claim about
  # "its buttons", plural, is a v1.2.0 vestige and is corrected here.
  mp_off="$(c4_count_re "$mp4" 'verticalCenterOffset:[[:space:]]*topInset\.height[[:space:]]*/[[:space:]]*2')"
  if [ "${mp_off:-0}" -lt 1 ]; then
    echo "FAIL: AC-11.1 -- MapPage.qml never offsets band content by topInset.height / 2;"
    echo "      the band would grow but its content -- the one button and the indicator -- would stay"
    echo "      under the cutout"
    fail=1
  fi
fi

# 3. StatusBanner applies the rule ONCE, inside the component (AC-11.29:
#    one rule, three sites -- not three correct copies).
if [ -f "$sb4" ]; then
  sb_h="$(strip_comments "$sb4" | grep -nE '^[[:space:]]*height[[:space:]]*:' || true)"
  sb_hn="$(printf '%s\n' "$sb_h" | grep -c '^[0-9]' || true)"
  c4_expect "$sb_hn" 1 "AC-11.8 -- StatusBanner.qml has $sb_hn top-level 'height:' line(s)"
  if [ "$sb_hn" = "1" ] && ! printf '%s\n' "$sb_h" | grep -qF '+ topInset.height'; then
    echo "FAIL: AC-11.8 -- StatusBanner.qml's height does not include '+ topInset.height';"
    echo "      banner text and its Retry/Dismiss targets stay under the display cutout"
    printf '%s\n' "$sb_h" | sed 's|^|  StatusBanner.qml:|'
    fail=1
  fi
  c4_expect "$(c4_count_re "$sb4" 'verticalCenterOffset:[[:space:]]*topInset\.height[[:space:]]*/[[:space:]]*2')" 1 \
    "AC-11.8 -- StatusBanner.qml must offset its content by topInset.height / 2 exactly once"
  c4_expect "$(c4_count_re "$sb4" '^[[:space:]]*property[[:space:]]+Item[[:space:]]+page[[:space:]]*:')" 1 \
    "AC-11.8 -- StatusBanner.qml must declare exactly one 'property Item page'"
fi

# 4. Both call sites pass their page. Counted positively per file AND in
#    total: with zero StatusBanner blocks the v1.6.1 wording passed.
sb_total=0
for rel in pages/MainPage.qml pages/DetailPage.qml; do
  f="$qml/$rel"
  if [ ! -f "$f" ]; then
    echo "FAIL: AC-11.8 -- qml/$rel is missing"
    fail=1
    continue
  fi
  n="$(c4_count_re "$f" '(^|[^A-Za-z0-9_])StatusBanner[[:space:]]*\{')"
  c4_expect "$n" 1 "AC-11.8 -- qml/$rel declares $n 'StatusBanner {' block(s)"
  p="$(block_body "$f" '(^|[^A-Za-z0-9_])StatusBanner[[:space:]]*[{]' \
       | grep -cE '^[0-9]+:[[:space:]]*page[[:space:]]*:[[:space:]]*page[[:space:]]*$' || true)"
  c4_expect "$p" 1 "AC-11.8 -- the StatusBanner block in qml/$rel binds 'page: page' $p time(s); without it the banner never clears the cutout"
  sb_total=$(( sb_total + n ))
done
c4_expect "$sb_total" 2 "AC-11.8 -- qml/pages/ holds $sb_total StatusBanner block(s) in total"

# ---- (c) MIT-QML-07(a): the rule component takes no part in stacking ----
# The pattern is deliberately WIDER than §17.8.1(c)'s `^[[:space:]]*z:`:
# proving this rule non-vacuous showed that a `property int z: 0`
# DECLARATION slips past that anchor, and a stacking property declared on
# the rule component is exactly as wrong as one bound on it. Both forms fail.
# STAGE-5: `readonly`/`default` prefixes are admitted too -- the stage-4
# widening still let `readonly property int z: 0` through, which is the very
# form the widening was written for (proven by mutation).
if [ -f "$tci" ]; then
  c4_expect "$(c4_count_re "$tci" '^[[:space:]]*((readonly|default)[[:space:]]+)*(property[[:space:]]+[A-Za-z0-9_]+[[:space:]]+)?z[[:space:]]*:')" 0 \
    "MIT-QML-07(a) -- TopCutoutInset.qml declares or binds z; it is a QtObject and participates in no layout or stacking"
fi

# ---- (d) US-11 / ADR-015: ONE my-position control -----------------------
#
# US-11 ships all-or-nothing (AC-11.34, NG-32): a half-merged control is how
# AC-11.13/AC-11.18 get regressed. The case is read from THIS EXPLICIT
# MARKER and never from the absence of a match, because absence is the HELD
# case by design -- so without the marker "held" and "forgotten" are
# indistinguishable (T-Q20). The marker lives in exactly one script so that
# "shipped" is one decision in one place; a second marker in
# check-security-gates.sh would be the two-decider shape MIT-INP-09 forbids.
US11_SHIPPED=1

echo "== US-11 / ADR-015 one my-position control (US11_SHIPPED=$US11_SHIPPED) =="
sc4="$root/src/search/SearchController.cpp"
if [ "$US11_SHIPPED" != "0" ] && [ "$US11_SHIPPED" != "1" ]; then
  echo "FAIL: US-11 -- US11_SHIPPED must be the literal 0 or 1, found '$US11_SHIPPED'"
  fail=1
elif [ ! -f "$mp4" ] || [ ! -f "$sc4" ]; then
  echo "FAIL: US-11 -- qml/pages/MapPage.qml or src/search/SearchController.cpp is missing"
  fail=1
else
  # followDevice()'s body: from its definition to the next line starting '}'.
  #
  # C++ comments are stripped FIRST, in BOTH forms -- see strip_comments().
  # Proving this rule non-vacuous showed that without it the §17.8.1(f)
  # synthetic negative -- disabling the `m_coverageCheckPending = true;` line
  # -- still SATISFIED the rule, because a raw grep matches the text of a
  # disabled statement just as happily as a live one. A gate that passes on a
  # mitigation that has been commented out is the failure class this whole
  # section exists to close.
  fd_body="$(strip_comments "$sc4" \
             | awk '/^void SearchController::followDevice\(\)/ {f=1} f {print} f && /^}/ {exit}')"
  fd_arm="$(printf '%s\n' "$fd_body" | grep -cE 'm_coverageCheckPending[[:space:]]*=[[:space:]]*true;' || true)"
  fd_eval="$(printf '%s\n' "$fd_body" | grep -cE 'evaluateCoverage\(\);' || true)"
  fd_setters="$(strip_comments "$sc4" | grep -cE 'm_coverageCheckPending[[:space:]]*=[[:space:]]*true;' || true)"

  if [ "$US11_SHIPPED" = "1" ]; then
    # 1. AC-11.13a verbatim. REQUIREMENTS §31.3: a `busy` term here is
    #    ineffective for the row it targets (hasFix is true in it) and
    #    recreates the BUG-04 trap for the duration of every search --
    #    a stage-5 High finding, counted here.
    c4_expect "$(strip_comments "$mp4" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' \
                 | grep -Fxc 'recentreEnabled: ToiletSearch.centreMode === ToiletSearch.Manual || PositionService.hasFix' || true)" 1 \
      "AC-11.13a -- MapPage.qml must carry the exact merged-control enabled expression exactly once"
    c4_expect "$(c4_count_fx "$mp4" 'recentreEnabled: PositionService.hasFix')" 0 \
      "AC-11.13a -- MapPage.qml still carries 'recentreEnabled: PositionService.hasFix' (BUG-04: no exit from a persisted Manual mode without a fix)"
    c4_expect "$(c4_count_re "$mp4" 'recentreEnabled:.*busy')" 0 \
      "AC-11.13a/§31.3 -- a 'busy' term in recentreEnabled protects nothing and breaks the no-fix exit"

    # 2. AC-11.18a: a non-interactive indicator, bound to centre MODE, never
    #    to a control's visibility -- v1.2.0's only indicator WAS a button.
    #    These are CORROBORATING properties of the MapPage element, not the
    #    thing that FINDS it: AC-13.48 MUST NOT 2 forbids locating the
    #    subject by an id, and RadiusHeader's indicator has no id at all, so
    #    an id-based rule could never be ONE rule for both surfaces. The
    #    census in 2b is what locates; this pins the shape of what it finds.
    c4_expect "$(c4_count_re "$mp4" '^[[:space:]]*id:[[:space:]]*manualIndicator[[:space:]]*$')" 1 \
      "AC-11.18a -- MapPage.qml must declare exactly one 'id: manualIndicator'"
    # NO head -1 ON THIS PATH (AC-13.48 MUST 7). The count above is asserted
    # to be exactly 1; if it is not, mi_prev is emptied and the clauses below
    # are skipped WITH the failure already recorded, rather than silently
    # taking the first of several.
    mi_prev="$(strip_comments "$mp4" | grep -nE '^[[:space:]]*id:[[:space:]]*manualIndicator[[:space:]]*$' \
               | cut -d: -f1)"
    if [ "$(printf '%s\n' "$mi_prev" | grep -c . || true)" != "1" ]; then
      mi_prev=""
    fi
    if [ -n "$mi_prev" ]; then
      if ! strip_comments "$mp4" | sed -n "$((mi_prev - 1))p" | grep -qE '^[[:space:]]*Label[[:space:]]*\{[[:space:]]*$'; then
        echo "FAIL: AC-11.18a -- manualIndicator is not the id of a 'Label {' block; the indicator must be a"
        echo "      LABEL, never a control (the exit moved to the bottom-right MapControls button)"
        fail=1
      fi
      mi_body="$(strip_comments "$mp4" | awk -v s="$((mi_prev - 1))" '
        NR == s { d = 1; print; next }
        d > 0 { print; n = gsub(/\{/, "{"); m = gsub(/\}/, "}"); d += n - m; if (d <= 0) exit }')"
      c4_expect "$(printf '%s\n' "$mi_body" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' \
                   | grep -Fxc 'visible: ToiletSearch.centreMode === ToiletSearch.Manual' || true)" 1 \
        "AC-11.18a -- the manualIndicator block must bind visibility to the centre MODE, exactly once"
      c4_expect "$(printf '%s\n' "$mi_body" | grep -cE 'onClicked|MouseArea|^[[:space:]]*z[[:space:]]*:' || true)" 0 \
        "AC-11.18a -- the manualIndicator block is interactive or restacks; it must be a plain non-interactive Label"
    fi

    # ================================================================
    # 2b. AC-13.48 / AC-13.15c -- THE MODE-INDICATOR CENSUS: DERIVED FROM
    #     THE GUARD, TREE-WIDE, CLASSIFIED IN THE TREE.
    #
    # WHAT WAS HERE, AND WHY IT WAS NOT ENOUGH (cycle-6 stage-5: GATE-1(b)
    # narrowed in round 2, RULED INSUFFICIENT BY MEASUREMENT in round 3).
    # Round 1 located the tested line by grepping the file for the wording
    # the gate HOPED to find and taking the first match -- so one decoy
    # anywhere in the file defeated every clause at once. Round 2
    # replaced that with an `id:` lookup, which IS fail-closed against
    # deleting or renaming the id; round 3 then measured SEVEN mutations that
    # stayed GREEN anyway, each a user-visible Manual-mode lie:
    #   1. MOVE the id off the real Label -- which then reads "Now searching
    #      map centre" -- onto an opacity: 0, Manual-guarded twin carrying
    #      the pinned literal. Four lines, inside the one file US-14 already
    #      changes.
    #   2. A SECOND Manual-guarded Label reading the bad wording.
    #   3. A Manual-guarded Label OUTSIDE manualColumn.
    #   4. A ONE-LINE `Label { width: parent.width; text: qsTr("...") }`
    #      INSIDE manualColumn. The `text:` count stayed 2, because a
    #      LINE-ANCHORED counter cannot see a second binding on one line --
    #      and the one-line form is exactly how the recorded decoy was
    #      written.
    #   5. DELETE RadiusHeader's `visible:` guard, so the indicator and the
    #      exit show unconditionally. MapPage's guard is pinned by AC-11.18a;
    #      RadiusHeader's was pinned by NOTHING.
    #   6. A progress Label on a THIRD surface.
    # The common cause is that the subject was located by an IDENTIFIER --
    # a thing no user can see -- while what the user read was a ROLE: the
    # app's statement of what the search is pinned to. AC-13.15c binds the
    # ROLE, and the role is derivable, because its whole definition is "the
    # thing shown because centreMode === Manual".
    #
    # HOW THE CENSUS WORKS, AND WHAT IT REFUSES TO USE.
    #   * MEMBERSHIP COMES FROM THE GUARD. Over all of qml/: every
    #     text-bearing element whose visibility is bound -- directly, through
    #     any ENCLOSING block, or through a SAME-FILE ALIAS of the predicate
    #     -- to ToiletSearch.centreMode === ToiletSearch.Manual.
    #   * ALIASES ARE FOLLOWED, AND THAT IS NOT DECORATION. MapPage.qml:20
    #     declares `readonly property bool manualCentre`, and the pulley
    #     MenuItem is reachable ONLY through it. So an alias-blind derivation
    #     under-counts the production corpus TODAY and fails its own census
    #     (AC-13.48 MUST 9). Measured: with alias following removed, the
    #     MenuItem drops out of the census and reappears as a MARKED ELEMENT
    #     THAT IS NOT A MEMBER -- a FAIL either way, on the shipped tree,
    #     which is the discrimination check §7.12.1 demands supplied by the
    #     tree instead of by a hand-made input.
    #   * NOTHING IS LOCATED BY AN id, A LITERAL, A LINE NUMBER OR A
    #     FIRST-MATCH TIE-BREAK (MUST NOT 2, MUST 6, MUST 7). The only
    #     literal this pin NAMES is the STRUCK one, which has no false-pass
    #     mode because it is an absence assertion (MUST 5). The wording under
    #     test is read OUT of the element the census found, and every
    #     literal-dependent clause works outward from there.
    #   * THE PARSER IS BRACE-STRUCTURAL, NOT LINE-ORIENTED (MIT-QML-13(d)).
    #     It tracks string literals, so a `{` or a `;` inside one cannot
    #     split a block, and it finds properties on ONE-LINE elements --
    #     which is mutation 4.
    #   * CLASSIFICATION IS READ FROM THE TREE, NEVER FROM A LIST IN HERE
    #     (AC-9.8's conviction). Each member carries objectName
    #     "manualModeIndicator" (role (a)) or "manualModeExit" (role (b)).
    #     It has to be MARKED rather than inferred because FR-21 DELIBERATELY
    #     FUSES the two roles on the RadiusHeader row -- both members sit
    #     inside one BackgroundItem with one onClicked -- so no structural
    #     rule can tell them apart, and a gate that guessed would be guessing
    #     exactly where the roles were merged on purpose. An unclassified
    #     member is a FAIL; a marker on an element that is NOT a member is
    #     also a FAIL, which is what closes mutation 1.
    #   * EXACTLY ONE (a) PER SURFACE. Zero is a FAIL (FR-24 requires the
    #     indicator whenever Manual holds, and a rule that passes on absence
    #     is MIT-QML-10); two or more is a FAIL diagnosed NG-54, because a
    #     second Manual-guarded sentence IS the second indicator NG-54
    #     forbids, whatever it is called.
    #   * THE FILE SET IS COMPARED, NOT SEARCHED. It must be exactly
    #     AC-13.18a's two surfaces; a third surface acquiring a Manual-guarded
    #     sentence is a new claim about the mode that nobody priced, and a
    #     missing one means a guard was deleted.
    #
    # THE RESIDUAL, STATED HERE RATHER THAN LEFT TO BE DISCOVERED
    # (REQUIREMENTS §53.4). A user-visible string on MapPage bound to NO
    # guard at all -- no `visible:`, or one that is neither the Manual
    # predicate nor a SearchController state -- enters no census, is tested by
    # no clause of AC-13.48, and the build goes green. NG-56 forbids new
    # MapPage wording outright this cycle and AC-13.44(4)/AC-13.46(2) govern
    # any state-bound sentence, but NONE of those is the participle rule.
    # Stage 1 foresaw, named and priced this: a wording that reads as an
    # activity reaching MapPage through a binding the census does not cover
    # is a stage-1 finding against AC-13.15c's SCOPE, not a gap to patch in
    # here, and NG-60 forbids answering it with a tree-wide participle scan.
    #
    # ----------------------------------------------------------------
    # ADR-035 / AC-14.29 (cycle 7, H-2): THE ROLE MARKER IS A CLAIM, NOT A
    # GRANT -- AND THE DEFAULT THEREFORE FLIPS.
    #
    # WHAT WAS WRONG. Everything above located the SUBJECT structurally and
    # then believed the objectName UNCONDITIONALLY, so ONE TOKEN EXEMPTED ANY
    # ELEMENT FROM EVERY WORDING CLAUSE. Cycle-7 stage 5 demonstrated it:
    # re-mark the real, VISIBLE MapPage Label `manualModeExit` -- it may then
    # read anything, including a participle -- and add a hidden but
    # Manual-guarded twin marked `manualModeIndicator` carrying the compliant
    # string. The whole gate exits 0, while the census note below PRINTS ITS
    # OWN EVIDENCE AGAINST ITSELF. Neither existing clause closes it: the
    # orphan rule (K records) fails a marker on an element that is NOT
    # Manual-guarded, and the twin IS guarded; "exactly one (a) per surface"
    # counts one (a), and the twin supplies it.
    #
    # OQ-34's ANSWER, AND IT IS THE UNEXPECTED HALF. NOTHING STRUCTURALLY
    # MAKES AN ELEMENT A MODE INDICATOR, AND THAT IS THE ANSWER. FR-21
    # DELIBERATELY fuses the two roles on RadiusHeader -- both sentences sit
    # inside one BackgroundItem with one onClicked -- so any rule that
    # separated them by structure would have BROKEN A REQUIREMENT rather than
    # fixed an instrument. The question that CAN be decided structurally is
    # the narrower one the instrument actually needs: IS THIS ELEMENT
    # ENTITLED TO THE ROLE-(b) EXEMPTION?
    #
    # Role (b) is the only role that BUYS anything: it exempts an element
    # from AC-13.15a(2)'s participle bright line and routes it to
    # AC-13.18a/NG-54 instead. Role (a) buys nothing -- it ATTRACTS clauses.
    # So:
    #   1. EVERY CENSUS MEMBER IS SUBJECT TO THE WORDING CLAUSES.
    #      `manualModeIndicator` stops being a grant and becomes a LABEL: it
    #      names which member AC-13.15c(2) counts, and nothing more. The
    #      hidden twin therefore GAINS NOTHING by being marked (a) -- and the
    #      gate never has to decide whether an element is "hidden", which is
    #      a question no textual scanner can answer honestly.
    #   2. `manualModeExit` IS AN EXEMPTION CLAIM THE TREE MUST SUPPORT. A
    #      member marked (b) is credited only if, walking the bparent chain
    #      the census ALREADY walks, from the element outward to and
    #      including its Manual guard, some enclosing block is interactive by
    #      declaration (onClicked/onPressed/onPressAndHold/onTriggered) or is
    #      of an enumerated control type. UNLISTED IS A FAIL, NOT A PASS.
    #
    # NEITHER REFUSAL DEPENDS ON DETECTING THAT THE TWIN IS HIDDEN, AND THAT
    # IS THE PROPERTY THAT MAKES THIS STRUCTURAL RATHER THAN HEURISTIC. Half
    # one is refused because a Label inside a SilicaFlickable inside a Page
    # is not the label of any control; half two is refused -- or rather
    # rendered inert, and then caught by "exactly one (a) per surface" the
    # moment it stands beside a genuine (a) -- because (a) confers no relief.
    # Visibility is never consulted, in either half.
    #
    # THE ALTERNATIVE THAT WILL OCCUR TO THE NEXT READER, REFUSED IN WRITING:
    # enumerate the ways to hide an element -- `visible: false`, `opacity: 0`,
    # `width: 0`, `scale: 0`, `x: -10000`. That is A BLACKLIST WITH A
    # PERMISSIVE DEFAULT: everything not listed passes, so it is defeated by
    # the next evasion nobody listed (a zero-height parent, a clip, a sibling
    # painted over it, a colour equal to the background), and REQUIREMENTS
    # 63.4 convicts one whole domain over exactly that shape. It also asks a
    # TEXTUAL SCANNER TO DECIDE WHAT THE DEVICE DRAWS, which BUG-03 settles:
    # a stacking or visibility claim in the source is not the truth on the
    # device. The rule below asks no such question.
    #
    # WHAT DOES NOT MOVE. RadiusHeader's FR-21 fused pair classifies EXACTLY
    # as it does today: the (a) Label claims no exemption so none is checked,
    # and the (b) Label's claim is supported twice over by the same
    # BackgroundItem (enumerated type AND a declared onClicked). A
    # discriminator that silently reclassified that pair would have broken a
    # requirement, and AC-14.29 makes that a FAIL, not a pass. No QML file is
    # edited by this change and MIT-QML-08's named expected diff is not
    # amended.
    # ================================================================
    c13_awk='
    function trim(x) { gsub(/^[ \t]+|[ \t]+$/, "", x); return x }
    # MIT-QML-13(d): A BINDING IS A STATEMENT, NOT A LINE. QML continues a
    # value onto the next line whenever the expression so far is incomplete,
    # and both halves of what this census reads are routinely split that way:
    #     visible:
    #         ToiletSearch.centreMode ===
    #             ToiletSearch.Manual
    #     text:
    #         qsTr("...")
    # Measured on this very rule during round 3: with an end-of-line value
    # terminator the guard read EMPTY, the element left the census, and the
    # split decoy went GREEN. A rule a reformat can switch off is not a rule.
    function open_value(v,   t) {
      if (pdep > 0) return 1
      t = trim(v)
      if (t == "") return 1
      return (t ~ /[-+*\/%=(,[?:&|!.<>~^]$/)
    }
    # ... and the mirror case, which round 3 also measured GREEN against the
    # first repair: the operator may LEAD the continuation instead of ending
    # the line before it --
    #     visible: ToiletSearch.centreMode
    #              === ToiletSearch.Manual
    # -- which QML accepts for the same reason (automatic semicolon insertion
    # does not fire where the next token can continue the expression). Both
    # spellings are ordinary clang-format/qmlformat output, so a rule that
    # only knew one of them is a rule a reformat can switch off.
    function leads_continuation(l,   t) {
      t = l; gsub(/^[ \t]+/, "", t)
      return (t ~ /^[-+*\/%=,?:&|.<>~^)\]]/)
    }
    function refs_pred(v,   t) {
      t = v; gsub(/[ \t]+/, " ", t)
      if (index(t, "ToiletSearch.centreMode === ToiletSearch.Manual") > 0) return 1
      if (aliases == "") return 0
      if (t ~ ("(^|[^A-Za-z0-9_.])(" aliases ")([^A-Za-z0-9_]|$)")) return 1
      if (t ~ ("[A-Za-z_][A-Za-z0-9_]*\\.(" aliases ")([^A-Za-z0-9_]|$)")) return 1
      return 0
    }
    # ADR-035 / AC-14.29 -- IS THIS BLOCK A CONTROL? Two positive tests, and
    # NOTHING ELSE COUNTS:
    #   (i) it DECLARES one of the four activation handlers as its own
    #       property (bhand[], set in finish() from the same tokeniser that
    #       reads visible:/text:/objectName:); or
    #  (ii) its TYPE is in ctltype[], a CLOSED, POSITIVELY-ENUMERATED set.
    # An UNLISTED TYPE IS A FAIL, NOT A PASS -- the MIT-QML-11(f) form, the one
    # this project already adopted for crediting contexts: an unclassified
    # context is refused exactly as an unclassified property is. Adding a
    # Silica type to ctltype[] is therefore a VISIBLE one-line change with a
    # reason in the commit, never a silent widening, and the day somebody
    # wraps the exit in a type that is not here the gate says so out loud
    # instead of quietly crediting it.
    # `btype[b] in ctltype` and never `ctltype[btype[b]]`: a subscript
    # REFERENCE creates the element in awk, and the alias fixpoint above
    # carries the measured scar from exactly that mistake.
    function interactive(b) { return (bhand[b] || (btype[b] in ctltype)) }
    function finish(   b, t, nm) {
      b = stk[top]; t = trim(val)
      # A bool PROPERTY DECLARATION is a candidate alias of the predicate.
      # Collected here, resolved to a fixpoint in END, so an alias OF an
      # alias counts and so does one whose value is split across lines --
      # the same tokeniser, the same continuation rule, no second scanner
      # and no line-anchored regex to go blind on a reformat.
      if (curProp ~ /^(readonly)?propertybool[A-Za-z_][A-Za-z0-9_]*$/) {
        nm = curProp; sub(/^(readonly)?propertybool/, "", nm); declval[nm] = t
      }
      else if (b > 0) {
        if (curProp == "visible") bvisrhs[b] = t
        else if (curProp == "text") { bhastext[b] = 1; btext[b] = t }
        else if (curProp == "objectName") { bobj[b] = t; gsub(/^"|"$/, "", bobj[b]) }
        # ADR-035: an ACTIVATION HANDLER DECLARED ON THIS BLOCK. b is
        # stk[top] and `{` has not been consumed yet when a braced handler
        # body arrives, so `onClicked: foo()` and `onClicked: { ... }` both
        # land on the OWNING block, not on the body. The value is not read
        # and must not be: what is asserted is that the block declares the
        # handler, not what the handler does.
        else if (curProp ~ /^on(Clicked|Pressed|PressAndHold|Triggered)$/) bhand[b] = 1
      }
      curProp = ""; pendProp = ""; val = ""
    }
    BEGIN {
      nb = 0; top = 0; stk[0] = 0; q = ""; curProp = ""; val = ""; lastTok = ""; pendProp = ""; pdep = 0; pending = 0; aliases = ""
      # The ADR-035 closed set, written once, here. Silica/QtQuick types whose
      # whole purpose is to be activated. NOT a blacklist and NOT extensible
      # by accident: see interactive() above.
      split("MenuItem BackgroundItem ListItem IconButton Button TextSwitch ComboBox MouseArea", _ct, " ")
      for (_cj in _ct) ctltype[_ct[_cj]] = 1
    }
    {
      line = $0; n = length(line); i = 1
      # A value left open at the end of the PREVIOUS line is resolved HERE,
      # where this line can be consulted, instead of being guessed there.
      if (pending) {
        pending = 0
        if (curProp != "") {
          if (open_value(val) || leads_continuation(line)) val = val " "
          else finish()
        }
      }
      while (i <= n) {
        c = substr(line, i, 1)
        if (q != "") {
          if (curProp != "") val = val c
          if (c == "\\") { if (curProp != "") val = val substr(line, i + 1, 1); i += 2; continue }
          if (c == q) q = ""
          i += 1; continue
        }
        if (c == "\"" || c == "\047") { q = c; if (curProp != "") val = val c; i += 1; continue }
        if (c == "(" || c == "[") { pdep += 1; if (curProp != "") val = val c; i += 1; continue }
        if (c == ")" || c == "]") { pdep -= 1; if (curProp != "") val = val c; i += 1; continue }
        if (c == "{") {
          if (curProp != "") finish()
          nb += 1; bstart[nb] = FNR; bparent[nb] = stk[top]
          btype[nb] = (pendProp != "" ? pendProp : lastTok)
          bvis[nb] = 0; bvisrhs[nb] = ""; btext[nb] = ""; bhastext[nb] = 0; bobj[nb] = ""; bhand[nb] = 0
          top += 1; stk[top] = nb; lastTok = ""; pendProp = ""; i += 1; continue
        }
        if (c == "}") {
          if (curProp != "") finish()
          if (top > 0) { bend[stk[top]] = FNR; top -= 1 }
          lastTok = ""; pendProp = ""; i += 1; continue
        }
        if (c == ";") { if (curProp != "" && pdep == 0) finish(); else if (curProp != "") val = val c; i += 1; continue }
        if (c == ":") {
          if (curProp == "" && lastTok != "") { curProp = lastTok; pendProp = lastTok; val = ""; lastTok = "" }
          else if (curProp != "") val = val c
          i += 1; continue
        }
        if (c ~ /[A-Za-z0-9_.]/) { if (curProp != "") val = val c; else lastTok = (lastTok c); i += 1; continue }
        if (curProp != "") val = val c
        else if (c != " " && c != "\t") lastTok = ""
        i += 1
      }
      if (curProp != "") { pending = 1 }
    }
    END {
      if (pending && curProp != "") finish()
      # The alias fixpoint: a bool property whose value names the predicate
      # is an alias, and so is one whose value names an alias already found.
      for (r = 0; r < 8; r++) {
        changed = 0
        # `(nm in isal)`, never `isal[nm]`: a subscript REFERENCE creates the
        # element in awk, so the second form would enrol every bool property
        # in the file as an alias of the predicate on the first pass. Measured:
        # it did, and the ordinary three-term visible: binding in
        # EmptyState.qml came out as an ambiguous Manual guard.
        for (nm in declval) if (!(nm in isal) && refs_pred(declval[nm])) { isal[nm] = 1; changed = 1 }
        a = ""
        for (nm in isal) a = (a == "" ? nm : a "|" nm)
        aliases = a
        if (!changed) break
      }
      for (k = 1; k <= nb; k++) {
        if (bvisrhs[k] == "") bvis[k] = 0
        else if (!refs_pred(bvisrhs[k])) bvis[k] = 0
        else bvis[k] = ((bvisrhs[k] ~ /\|\|/ || bvisrhs[k] ~ /!/) ? 2 : 1)
      }
      for (k = 1; k <= nb; k++) {
        # ADR-035: sup/chain are accumulated ON THE WALK THE CENSUS ALREADY
        # DOES -- the same bparent chain, the same single pass, no second
        # scanner and no second tokeniser (the AC-13.48 form rules). The walk
        # stops AT the Manual guard, inclusive, which is the outward limit
        # ADR-035 decision 2 names. Stopping short of the document root can
        # only find FEWER interactive blocks than walking to it would, so
        # the truncation is fail-CLOSED and never the other way round.
        g = 0; amb = 0; p = k; sup = 0; supat = ""; chain = ""
        while (p > 0) {
          ent = (btype[p] == "" ? "?" : btype[p]) ":" bstart[p]
          if (bhand[p]) ent = ent "(handler)"
          if (bvis[p] == 1) ent = ent "(manual-guard, walk stops here)"
          chain = chain (chain == "" ? "" : " < ") ent
          if (!sup && interactive(p)) {
            # BOTH reasons are reported when both hold, so the note never
            # implies the credit rested on one test when it rested on two.
            why = ""
            if (bhand[p]) why = "declares an activation handler"
            if (btype[p] in ctltype) why = (why == "" ? "" : why " + ") "enumerated control type"
            sup = 1; supat = (btype[p] == "" ? "?" : btype[p]) ":" bstart[p] " [" why "]"
          }
          if (bvis[p] == 1) { g = 1; break }
          if (bvis[p] == 2) { amb = 1; break }
          p = bparent[p]
        }
        if (amb) { printf "A\t%d\t%s\n", bstart[p], bvisrhs[p]; continue }
        if (g && bhastext[k]) {
          printf "M\t%d\t%s\t%s\t%s\n", bstart[k], btype[k], (bobj[k] == "" ? "-" : bobj[k]), btext[k]
          # THE CLAIM, ADJUDICATED. Only role (b) is adjudicated because only
          # role (b) BUYS anything; role (a) is a label naming which member
          # AC-13.15c(2) counts and it buys no relief, so there is nothing to
          # check and nothing an attacker gains by writing it.
          if (bobj[k] == "manualModeExit") {
            if (sup) printf "B\t%d\t%s\t%s\n", bstart[k], btype[k], supat
            else     printf "X\t%d\t%s\t%s\n", bstart[k], btype[k], chain
          }
        }
        else if (bobj[k] == "manualModeIndicator" || bobj[k] == "manualModeExit") printf "K\t%d\t%s\n", bstart[k], bobj[k]
      }
    }'
    # THE SAME RULE RUNS OVER EVERY .qml IN THE TREE, with NO PER-FILE
    # BRANCH IN THE LOCATOR: one awk, one invocation per file, identical
    # arguments. The two surfaces are named further down only where the
    # CRITERION itself names them -- the file-set comparison (AC-13.15c(1))
    # and the one-indicator-per-surface count (AC-13.15c(2)) -- and the
    # clauses applied to what is found are the same on both.
    c13_census=""
    while IFS= read -r _f; do
      _rel="${_f#$root/}"
      _out="$(strip_comments "$_f" | awk "$c13_awk")"
      if [ -n "$_out" ]; then
        c13_census="$c13_census$(printf '%s\n' "$_out" | sed "s|^|$_rel\t|")"$'\n'
      fi
    done < <(find "$qml" -name '*.qml' | sort)

    # MUST 8: fail loud on absence. A missing surface, an empty census or an
    # unreadable file is a FAIL naming the missing thing -- never exit 0.
    for _f in "$mp4" "$qml/components/RadiusHeader.qml"; do
      if [ ! -f "$_f" ] || [ ! -r "$_f" ]; then
        echo "FAIL: AC-13.48 MUST 8 -- ${_f#$root/} is missing or unreadable; this pin checks a source form"
        echo "      and cannot pass on an absent file (MIT-QML-10)."
        fail=1
      fi
    done
    c13_amb="$(printf '%s' "$c13_census" | awk -F'\t' '$2 == "A"')"
    c13_orphan="$(printf '%s' "$c13_census" | awk -F'\t' '$2 == "K"')"
    c13_mem="$(printf '%s' "$c13_census" | awk -F'\t' '$2 == "M"')"
    c13_n="$(printf '%s' "$c13_mem" | grep -c . || true)"
    # ADR-035 / AC-14.29: the adjudicated role-(b) claims. B = supported,
    # X = claimed and NOT supported.
    c13_ok_b="$(printf '%s' "$c13_census" | awk -F'\t' '$2 == "B"')"
    c13_bad_b="$(printf '%s' "$c13_census" | awk -F'\t' '$2 == "X"')"
    c13_nb="$(printf '%s\n%s' "$c13_ok_b" "$c13_bad_b" | grep -c . || true)"
    if [ -n "$c13_amb" ]; then
      echo "FAIL: AC-13.48 MUST 7 -- a 'visible:' binding names the Manual-centre predicate inside a"
      echo "      negation or a disjunction, so this rule cannot say whether what it guards is shown ONLY"
      echo "      in Manual mode. It refuses to guess in either direction:"
      printf '%s\n' "$c13_amb" | sed 's|^|        |'
      fail=1
    fi
    if [ "$c13_n" -eq 0 ]; then
      echo "FAIL: AC-13.48 MUST 8 -- the AC-13.15c census is EMPTY: no text-bearing element anywhere in qml/"
      echo "      is guarded by ToiletSearch.centreMode === ToiletSearch.Manual. FR-24 requires the indicator"
      echo "      whenever Manual holds, and a rule that passes on absence is MIT-QML-10."
      fail=1
    fi
    if [ -n "$c13_orphan" ]; then
      echo "FAIL: AC-13.15c(2) -- an element carries a mode-role marker but is NOT in the census, i.e. it is"
      echo "      not shown because centreMode === Manual. The marker follows the GUARD; moving it onto an"
      echo "      unguarded twin is round-3 mutation 1 and is refused here:"
      printf '%s\n' "$c13_orphan" | sed 's|^|        |'
      fail=1
    fi
    # AC-14.29 / ADR-035 (H-2): THE ROLE-(b) EXEMPTION IS A CLAIM, AND THIS
    # IS WHERE THE TREE IS MADE TO SUPPORT IT. See the design block above for
    # why the question is "is the exemption supported?" and not "which of two
    # labels is the exit?" -- FR-21 fuses the roles on purpose, and a
    # discriminator that reclassified that pair would have broken a
    # requirement.
    if [ -n "$c13_bad_b" ]; then
      echo "FAIL: AC-14.29/ADR-035 -- an element claims the role-(b) exemption [objectName: manualModeExit]"
      echo "      and is NOT the label of any control. The marker is a CLAIM, not a GRANT: it exempts the"
      echo "      element from AC-13.15a(2)'s participle bright line, so the tree has to support it. Walking"
      echo "      the census's own bparent chain from the element outward to and including its Manual guard,"
      echo "      NO enclosing block declares onClicked/onPressed/onPressAndHold/onTriggered and none is of"
      echo "      an enumerated control type (MenuItem, BackgroundItem, ListItem, IconButton, Button,"
      echo "      TextSwitch, ComboBox, MouseArea). AN UNLISTED TYPE IS A FAIL, NOT A PASS (MIT-QML-11(f)):"
      echo "      if the exit really is inside a control this gate does not know about, ADD THAT TYPE to the"
      echo "      set in c13_awk with a reason -- that is a visible one-line change, and the silence it"
      echo "      replaces is how one objectName token used to exempt any element from every wording clause."
      echo "      Nothing here consults visibility (BUG-03: what the source claims is not what the device"
      echo "      draws). Chain shown outward from the element, guard last:"
      printf '%s\n' "$c13_bad_b" | sed 's|^|        |'
      fail=1
    fi
    # MIT-QML-08(e): the discriminator must have RUN. A tree with no role-(b)
    # member at all would satisfy the zero-count above vacuously, so the
    # positive count is asserted first. It cannot be reached today without
    # also tripping the unclassified-member clause below, and that is the
    # point: two layers, not one.
    if [ "$c13_nb" -eq 0 ]; then
      echo "FAIL: AC-14.29/ADR-035 (MIT-QML-08(e)) -- no census member carries the role-(b) marker anywhere in"
      echo "      qml/, so the exemption discriminator adjudicated NOTHING and its zero-count above passed"
      echo "      vacuously. AC-13.18a requires the exit to exist; a rule that passes on absence is MIT-QML-10."
      fail=1
    fi
    c13_bad="$(printf '%s' "$c13_mem" | awk -F'\t' '$5 != "manualModeIndicator" && $5 != "manualModeExit"')"
    if [ -n "$c13_bad" ]; then
      echo "FAIL: AC-13.15c(2) -- a Manual-guarded, text-bearing element is UNCLASSIFIED. Every census member"
      echo "      is exactly one of (a) the mode indicator [objectName: manualModeIndicator] or (b) the label"
      echo "      of a control that exits Manual mode [objectName: manualModeExit]. The TREE has to say"
      echo "      which, because FR-21 fuses the two roles on the RadiusHeader row and no structural rule can"
      echo "      tell them apart. Unclassified members:"
      printf '%s\n' "$c13_bad" | sed 's|^|        |'
      fail=1
    fi
    # MUST 1 / AC-13.15c(1): the file set is COMPARED against AC-13.18a's two
    # surfaces. Derived on the left, required on the right.
    c13_files="$(printf '%s' "$c13_mem" | cut -f1 | sort -u | tr '\n' ' ' | sed 's/ *$//')"
    if [ "$c13_files" != "qml/components/RadiusHeader.qml qml/pages/MapPage.qml" ]; then
      echo "FAIL: AC-13.15c(1)/AC-13.18a -- the set of files carrying a Manual-guarded sentence must be exactly"
      echo "      {qml/components/RadiusHeader.qml, qml/pages/MapPage.qml}. A third surface making a claim"
      echo "      about the mode is a claim nobody priced; a missing one means the guard was deleted and the"
      echo "      indicator and the exit now show unconditionally. Found: ${c13_files:-(none)}"
      fail=1
    fi
    # Exactly one (a) per surface, over the two required surfaces.
    c13_lits=""
    for _rel in qml/components/RadiusHeader.qml qml/pages/MapPage.qml; do
      _ind="$(printf '%s' "$c13_mem" | awk -F'\t' -v r="$_rel" '$1 == r && $5 == "manualModeIndicator"')"
      _nind="$(printf '%s\n' "$_ind" | grep -c . || true)"
      if [ "$_nind" -eq 0 ]; then
        echo "FAIL: AC-13.15c(2) -- $_rel has NO Manual-guarded element classified as the mode indicator."
        echo "      Zero is a FAIL: FR-24 requires the indicator whenever Manual holds, and a rule that passes"
        echo "      on absence is MIT-QML-10. Members found on this surface:"
        printf '%s\n' "$c13_mem" | awk -F'\t' -v r="$_rel" '$1 == r' | sed 's|^|        |'
        fail=1
        continue
      fi
      if [ "$_nind" -gt 1 ]; then
        echo "FAIL: NG-54 (via AC-13.15c(2)) -- $_rel carries $_nind Manual-guarded mode indicators. A second"
        echo "      Manual-guarded sentence IS the second indicator NG-54 forbids, whatever it is called."
        echo "      Every candidate is named, because this rule never tie-breaks (AC-13.48 MUST 7):"
        printf '%s\n' "$_ind" | sed 's|^|        |'
        fail=1
      fi
      # THE WORDING CLAUSES, applied to EVERY member classified (a) on this
      # surface -- not to one line, and not to whichever line carried the
      # words the gate hoped to find.
      while IFS= read -r _row; do
        [ -n "$_row" ] || continue
        _ln="$(printf '%s' "$_row" | cut -f3)"
        _tx="$(printf '%s' "$_row" | cut -f6)"
        # AC-13.16a(b): ONE bare qsTr literal, at most 24 characters. The
        # one-literal shape is what forbids .arg(), concatenation and a
        # ternary from smuggling a longer or a computed string past the
        # budget. The bound is device evidence: the user READ a 24-character
        # string at default font on the target, and MapPage caps the band
        # button at exactly half the band, so the indicator is guaranteed
        # the other half.
        if ! printf '%s' "$_tx" | grep -qE '^qsTr\("[^"]{1,24}"\)$'; then
          echo "FAIL: AC-13.16a(b) -- $_rel:$_ln: the mode indicator's text must be ONE bare qsTr literal of"
          echo "      at most 24 characters. Found: $_tx"
          fail=1
          continue
        fi
        _lit="$(printf '%s' "$_tx" | sed -E 's/^qsTr\("(.*)"\)$/\1/')"
        # AC-13.15a(2), THE BRIGHT LINE, AS A DECLARED OVER-APPROXIMATION
        # (AC-12.5b). AC-13.15a(2) is about a HEAD VERB. THIS CLAUSE CANNOT
        # PARSE A SENTENCE AND DOES NOT CLAIM TO, and it must not be
        # described as "the head-verb test, implemented". What it refuses is
        # a LEXICAL CLASS: any token ending in -ing, in any position, in any
        # case. That is strictly STRONGER than the requirement -- a string
        # with no -ing word cannot have a present participle as its head verb
        # -- so the mechanical test IMPLIES the rule without judging grammar.
        #
        # WHAT WAS HERE, AND WHY IT WAS THE THING IT EXISTS TO CATCH: the
        # pattern was `qsTr\("[A-Za-z]+ing ` , which fires only on a
        # LOWERCASE participle in FIRST-TOKEN position FOLLOWED BY A SPACE,
        # so all four of "Now searching map centre", "Map centre searching
        # now", "SEARCHING map centre" and "Currently searching here" were
        # GREEN -- and `searching` IS the head verb of the first, which is
        # exactly what AC-13.15a(2) binds.
        #
        # IT IS SOUND ONLY BECAUSE THE SET IS ONE MODE-NAMING SENTENCE PER
        # SURFACE, where a false RED costs a rejected wording with a named
        # reason, argued out loud by whoever proposes it, and a false GREEN
        # is US-14 shipping again. The clause runs on the LITERAL's
        # characters, so no neighbouring property and no comment can feed it
        # or starve it. A PER-STRING ALLOWLIST HERE IS FORBIDDEN OUTRIGHT
        # (MUST 4): a plausible honest wording blocked by this clause --
        # "Not following you" is the realistic one -- is resolved by stage 1
        # amending the rule IN WRITING, never by annotating around the
        # tripwire. NG-60 forbids widening this scan past the governed
        # member, in this cycle or a later one.
        if printf '%s' "$_lit" | grep -qiE '(^|[^A-Za-z])[A-Za-z]*ing([^A-Za-z]|$)'; then
          echo "FAIL: AC-13.15a(2) -- $_rel:$_ln: the mode indicator must name a STATE, not report progress."
          echo "      Its OWN literal carries a word ending in -ing, which this gate refuses as a lexical"
          echo "      class rather than judging whether it is the head verb. Found: $_tx"
          fail=1
        fi
        # Exactly once in its own file -- with the literal taken FROM THE
        # MEMBER (MUST 6), never named here.
        _cnt="$(c4_count_fx "$root/$_rel" "$_tx")"
        if [ "${_cnt:-0}" != "1" ]; then
          echo "FAIL: AC-11.18a/AC-13.18a -- $_rel: the mode indicator's own string appears ${_cnt:-0} time(s)"
          echo "      in its file; it must appear exactly once. A duplicate elsewhere in the file is the"
          echo "      round-1 decoy: something for a literal-matching rule to find instead of the indicator."
          fail=1
        fi
        c13_lits="$c13_lits$_rel	$_lit"$'\n'
      done < <(printf '%s\n' "$_ind")
    done
    # AC-13.18a: the two surfaces agree -- compared between the two members
    # the census classified, never against a literal written in here.
    c13_distinct="$(printf '%s' "$c13_lits" | cut -f2 | sort -u | grep -c . || true)"
    if [ "$c13_distinct" != "1" ]; then
      echo "FAIL: AC-13.18a -- the two mode-indicator surfaces must carry the SAME wording (both sites move"
      echo "      together; §50.4.4's three divergence conditions are not met). Found:"
      printf '%s\n' "$c13_lits" | sed 's|^|        |'
      fail=1
    fi
    # MUST 5: the STRUCK wording, FILE-WIDE on both surfaces. This is the ONLY
    # clause of this pin with surface scope and the only literal it names --
    # legitimately, because stage 1 has FORBIDDEN that string, so an absence
    # assertion on it has no false-positive mode and no false-pass mode. Stage
    # 1 maintains the struck list; it has one entry today, and adding to it is
    # a stage-1 act.
    for _rel in qml/components/RadiusHeader.qml qml/pages/MapPage.qml; do
      c4_expect "$(c4_count_fx "$root/$_rel" 'Searching around the map centre')" 0 \
        "US-14/FR-34 -- the struck cycle-4 participle wording must not survive anywhere in $_rel"
    done
    if [ "$fail" -eq 0 ]; then
      echo "  note: AC-13.48 census -- $c13_n Manual-guarded text-bearing element(s) in qml/, on exactly"
      echo "        {qml/components/RadiusHeader.qml, qml/pages/MapPage.qml}, every one classified in the"
      echo "        tree, exactly one mode indicator per surface, both carrying the same wording:"
      printf '%s\n' "$c13_mem" | sed 's|^|          |'
      echo "  note: AC-14.29/ADR-035 -- $c13_nb role-(b) exemption claim(s) adjudicated against the tree, all"
      echo "        supported by an enclosing control (type, or a declared activation handler):"
      printf '%s\n' "$c13_ok_b" | sed 's|^|          |'
    fi
    unset _f _rel _out _ind _nind _row _ln _tx _lit _cnt

    # 3. The header band's "Use my position" Button is GONE; the pulley item
    #    stays (AC-11.15a: not visible at rest, so it cannot cause the
    #    visual ambiguity US-11 exists to remove).
    c4_expect "$(c4_count_fx "$mp4" 'qsTr("Use my position")')" 1 \
      "FR-23 -- MapPage.qml must name 'Use my position' exactly once (the pulley item; the header button is removed)"

    # 5. MIT-POL-10 present, and IN THE RIGHT PLACE. AC-11.46(3): only the
    #    SEARCH is deferred -- the mode flip, the persisted flag,
    #    centreChanged, setCentre and loadFromCache all precede the guard,
    #    so the AC-11.18a indicator re-evaluates immediately.
    c4_expect "$fd_arm" 1 \
      "MIT-POL-10 -- followDevice() must arm m_coverageCheckPending exactly once"
    c4_expect "$fd_eval" 1 \
      "MIT-POL-10 -- followDevice() must still call evaluateCoverage() exactly once (on the idle path)"
    if [ "$fd_arm" = "1" ] && [ "$fd_eval" = "1" ]; then
      arm_ln="$(printf '%s\n' "$fd_body" | grep -nE 'm_coverageCheckPending[[:space:]]*=[[:space:]]*true;' | cut -d: -f1)"
      ev_ln="$(printf '%s\n' "$fd_body" | grep -nE 'evaluateCoverage\(\);' | cut -d: -f1)"
      if [ "$arm_ln" -ge "$ev_ln" ]; then
        echo "FAIL: MIT-POL-10 -- the busy guard must precede evaluateCoverage() in followDevice();"
        echo "      found the arm at body line $arm_ln and evaluateCoverage() at $ev_ln"
        fail=1
      fi
      # AC-11.46(3), THE OTHER HALF OF THE POSITION -- added at stage 5.
      # ARCHITECTURE §17.4.7 says "§17.8.1(d) makes the position a gate" for
      # a guard sitting AFTER loadFromCache(); only the evaluateCoverage()
      # side was actually enforced. Proven by mutation: HOISTING the guard to
      # the top of followDevice() -- the exact BUG-04-shaped "simplification"
      # §17.4.7's "what breaks" list enumerates, which defers the mode flip,
      # the persisted flag, centreChanged, setCentre and loadFromCache and
      # leaves the control enabled but DEAD -- still yielded fd_arm=1,
      # fd_eval=1, arm_ln<ev_ln, fd_setters=3 and a PASSING script. Only the
      # host tests caught it, so AC-11.46(3) had one layer of defence, not two.
      lfc_n="$(printf '%s\n' "$fd_body" | grep -cE 'loadFromCache\(\);' || true)"
      if [ "$lfc_n" != "1" ]; then
        echo "FAIL: AC-11.46(3) -- followDevice() must call loadFromCache() exactly once"
        echo "      (expected 1, found $lfc_n); the position of the MIT-POL-10 guard is checked against it"
        fail=1
      else
        lfc_ln="$(printf '%s\n' "$fd_body" | grep -nE 'loadFromCache\(\);' | cut -d: -f1)"
        if [ "$lfc_ln" -ge "$arm_ln" ]; then
          echo "FAIL: AC-11.46(3) -- the MIT-POL-10 guard must sit AFTER loadFromCache() in followDevice();"
          echo "      found loadFromCache() at body line $lfc_ln and the arm at $arm_ln."
          echo "      Only the SEARCH may be deferred: the mode flip, the persisted flag, centreChanged,"
          echo "      setCentre and loadFromCache must all run first, or the AC-11.18a indicator, the"
          echo "      pulley item and the RadiusHeader row stay visible for the whole search and the"
          echo "      merged control becomes enabled-but-dead -- BUG-04 recreated by its own fix."
          fail=1
        fi
      fi
    fi
    c4_expect "$(printf '%s\n' "$fd_body" | grep -cE 'cancel\(|startQuery\(|request\(' || true)" 0 \
      "MIT-POL-10 -- followDevice() must not cancel or issue a request itself; an automatic query never cancels a manual one"
    # 6. File-wide setter count: start(), the NotAllowed/Busy refusal, and
    #    now followDevice() (was 2 before cycle 4).
    # FOUR sites since 1.8.5: followDevice()'s busy guard, start(), the
    # NotAllowed/Busy refusal in startQuery(), and onQueryFailed()'s
    # Cancelled branch -- a query aborted by the foreground gate re-arms the
    # check so the search runs again on resume instead of leaving the UI in
    # Querying ("Searching...") forever. consumePendingCoverageCheck() will
    # not act on it while the app is backgrounded.
    c4_expect "$fd_setters" 4 \
      "MIT-POL-10 -- SearchController.cpp arms m_coverageCheckPending from $fd_setters site(s)"
  else
    # HELD (AC-11.34, NG-32): none of the edits is made. Asserted, not
    # assumed -- so a tree where US-11 was simply forgotten still fails.
    c4_expect "$(c4_count_fx "$mp4" 'qsTr("Use my position")')" 2 \
      "AC-11.34 -- held US-11 requires 'Use my position' twice in MapPage.qml (header button + pulley item)"
    c4_expect "$(c4_count_fx "$mp4" 'recentreEnabled: PositionService.hasFix')" 1 \
      "AC-11.34 -- held US-11 requires the v1.2.0 recentreEnabled binding"
    # MIT-QML-13(c) RAW SITE, chosen: in a HELD tree MapPage.qml must not
    # carry the merge even as a note about one, so a comment naming it IS
    # the partial merge NG-32 forbids.
    c4_expect "$(grep -Fc 'manualIndicator' "$mp4" || true)" 0 \
      "NG-32 -- held US-11 forbids the AC-11.18a indicator (no partial merge)"
    c4_expect "$(grep -Fc 'Searching around the map centre' "$mp4" || true)" 0 \
      "NG-32 -- held US-11 forbids the AC-11.18a indicator string in MapPage.qml"
    c4_expect "$fd_arm" 0 \
      "AC-11.34 -- MIT-POL-10 ships with US-11 or is excised with it; held US-11 forbids the guard in followDevice()"
    c4_expect "$fd_eval" 1 \
      "AC-11.34 -- held US-11 requires the v1.2.0 unconditional evaluateCoverage() in followDevice()"
    c4_expect "$fd_setters" 2 \
      "AC-11.34 -- held US-11 requires the v1.2.0 m_coverageCheckPending setter count"
  fi
fi
# 4. The FR-21 gate above pins followDevice() at 3 / 2 / 1 in BOTH cases:
#    shipped, MapPage's two are the pulley item and the merged control's
#    handler; held, they are the header button and the pulley item. That is
#    why the handler lives in MapPage.qml and not in MapControls.qml.

# ---- (e) US-12 / ADR-016: the cover ------------------------------------
#
# Clause 1 (existence) ran with the MIT-POS-01 block above, and the two
# pre-existing `[ -d ... ] &&` greps were restructured to sit behind it.
echo "== US-12 / ADR-016 cover facts row and the frozen clock =="
if [ -f "$coverpage" ]; then
  # OQ-12 / AC-11.20a: while the cover is on screen the app is not
  # Qt::ApplicationActive, so ClockService's minute tick is stopped. A
  # DISPLAYED open/closed claim could only be kept inside the 60 s bound by
  # a periodic wake-up -- i.e. a timer, which NG-25/NFR-04/MIT-POL-01
  # forbid. So the clock-dependent values are not rendered at all: the
  # element is ABSENT, never substituted by the hours-unknown wording
  # (AC-11.20c), and never a stale claim.
  #
  # RAW grep, comments included: a comment naming one of these identifiers
  # is the shape of a future edit that renders them, and the architecture's
  # own §17.5.1 comment text was reworded so that it does not trip its own
  # gate.
  #
  # MIT-QML-09(a) (cycle 5): these three groups run over the CLOSURE of
  # qml/cover/, not over the directory. See the MIT-QML-09 block above.
  for needle in 'ClockService' 'nowUtc' 'OpenNow' 'ClosedNow'; do
    h="$(closure_grep -F "$needle")"
    if [ -n "$h" ]; then
      echo "FAIL: AC-11.20a/OQ-12 -- the qml/cover/ CLOSURE names '$needle'; the cover may render no"
      echo "      clock-derived open/closed claim (closure = $cover_closure)"
      printf '%s\n' "$h" | sed 's|^|  |'
      fail=1
    fi
  done
  h="$(closure_grep -E 'Timer[[:space:]]*\{')"
  if [ -n "$h" ]; then
    echo "FAIL: NG-25/MIT-POL-01 -- the qml/cover/ CLOSURE declares a Timer; the cover gets no"
    echo "      periodic wake-up (closure = $cover_closure)"
    printf '%s\n' "$h" | sed 's|^|  |'
    fail=1
  fi
  # AC-11.25 / NG-28: derived enums only, never a raw OSM tag string. The
  # raw keys ToiletListModel::get() returns are fee, charge, openingHours,
  # wheelchair and access; the DERIVED ones are feeState, wheelchairState,
  # openState -- and those are exactly what the facts row is required to
  # read.
  #
  # DEVIATION FROM ARCHITECTURE §17.8 / §17.8.1(e) item 3, deliberate and
  # recorded here, because it is the same class of error §17.0 item 1 caught
  # elsewhere -- a gate written to a description of the tree that the tree
  # does not match. That list is given as the FIXED strings '.fee' and
  # '.wheelchair'. As fixed strings they match `cover.record.feeState` and
  # `cover.record.wheelchairState`, which §17.5.2 in the SAME document
  # REQUIRES the facts row to read; and merely anchoring them at a
  # non-identifier character still matches the `_shown.fee` /
  # `_shown.wheelchair` keys §17.5.2 also prescribes. The rule is therefore
  # written against what it actually means: the raw key is only reachable
  # through the QVariantMap ToiletListModel::get() returns, i.e. as
  # `record.<key>`, so that is what is forbidden. Derived enums
  # (`record.feeState`) and the local `_shown` keys are permitted; a genuine
  # raw read (`record.fee`, `record.openingHours`) still fails.
  # MIT-QML-09(a) (cycle 5): over the CLOSURE, not the directory.
  h="$(closure_grep -E 'record\.(fee|charge|wheelchair|access|openingHours)([^A-Za-z0-9_]|$)')"
  if [ -n "$h" ]; then
    echo "FAIL: AC-11.25/NG-28 -- the qml/cover/ CLOSURE reads a raw OSM tag string off the record;"
    echo "      the cover renders derived enums only, never an attacker-editable tag value"
    echo "      (closure = $cover_closure)"
    printf '%s\n' "$h" | sed 's|^|  |'
    fail=1
  fi

  # Positive markers (strip_comments): the badges EXIST and read what they
  # are allowed to read. AC-11.39 -- zero new translatable strings: under
  # lupdate a source string PLUS a disambiguation comment is a DIFFERENT
  # message, so qsTr("Open") must appear with no comment (it has none at
  # ToiletDelegate.qml:134) and qsTr("Hours", ...) must appear with its.
  c4_expect "$(c4_count_re "$coverpage" 'qsTr\("Open"\)')" 1 \
    "AC-11.42 -- CoverPage.qml must carry the clock-invariant Open badge's qsTr(\"Open\") exactly once"
  c4_expect "$(c4_count_re "$coverpage" 'qsTr\("Open",')" 0 \
    "AC-11.39 -- a disambiguated qsTr(\"Open\", ...) is a NEW translatable message; the literal is reused verbatim"
  c4_expect "$(c4_count_re "$coverpage" 'qsTr\("Open now"')" 0 \
    "OQ-15/AC-11.43 -- the cover uses the short wording family; \"Open now\" invites a clock-derived reading"
  c4_expect "$(c4_count_fx "$coverpage" 'qsTr("Hours", "list badge: opening hours are unknown")')" 1 \
    "AC-11.21 -- CoverPage.qml must carry the hours-unknown badge literal with its existing comment exactly once"

  # AC-11.43(a) made STRUCTURAL: the invariant flag is read on ONE line, and
  # that line names nothing else -- so no openState, date or time value can
  # enter the Open badge's render condition. The strict '=== true' makes an
  # absent or non-boolean key read as ABSENT, never as shown.
  ao_lines="$(strip_comments "$coverpage" | grep -Fn 'alwaysOpen' || true)"
  ao_n="$(printf '%s\n' "$ao_lines" | grep -c '^[0-9]' || true)"
  c4_expect "$ao_n" 1 "AC-11.43(a) -- CoverPage.qml names 'alwaysOpen' on $ao_n line(s)"
  if [ "$ao_n" = "1" ]; then
    ao_trim="$(printf '%s\n' "$ao_lines" | sed 's/^[0-9]*://' | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
    ao_want='readonly property bool _openAlwaysEligible: cover.haveRecord && cover.record.alwaysOpen === true'
    if [ "$ao_trim" != "$ao_want" ]; then
      echo "FAIL: AC-11.43(a) -- the alwaysOpen line must be exactly:"
      echo "        $ao_want"
      echo "      found:"
      echo "        $ao_trim"
      fail=1
    fi
  fi
  c4_expect "$(c4_count_fx "$coverpage" 'OpenUnknown')" 1 \
    "AC-11.20b -- CoverPage.qml must consult OpenUnknown on exactly one line (the unknown badge's eligibility, and nothing else)"

  # MIT-QML-01 as a count rather than a heuristic: every Label on the cover
  # and in FactBadge sets textFormat explicitly. The four new badges are
  # FactBadge {} blocks, not Label {} blocks, so the equality is preserved
  # by design and fails on a Label added without a textFormat.
  for rel in cover/CoverPage.qml components/FactBadge.qml; do
    f="$qml/$rel"
    # Existence is asserted above (cover) and in the FR-22 section
    # (FactBadge), so a missing file has already FAILed loudly rather than
    # silently skipping this count.
    if [ ! -f "$f" ]; then
      echo "FAIL: MIT-QML-01 -- qml/$rel is missing; its PlainText count cannot be checked"
      fail=1
      continue
    fi
    nl="$(c4_count_re "$f" '(^|[^A-Za-z0-9_])Label[[:space:]]*\{')"
    nt="$(c4_count_fx "$f" 'textFormat: Text.PlainText')"
    if [ "$nl" != "$nt" ]; then
      echo "FAIL: MIT-QML-01 -- qml/$rel has $nl 'Label {' block(s) but $nt 'textFormat: Text.PlainText' line(s)"
      fail=1
    fi
  done
fi

# ======================================================================
# CYCLE 5 gates
# ======================================================================

# ---- FR-28 / ADR-018: keyed banner notes (BUG-09) ----------------------
#
# The 1.3.0 defect was structural, not a typo: MainPage's _bannerText() had
# four branches and only three dismissal flags, and `storageResetDismissed`
# was never reset anywhere -- so one Dismiss could permanently suppress the
# MIT-STO-05 "Saved results were reset" notice, the exact silent-data-loss
# outcome that notice exists to prevent. The fix makes the flagless case
# UNREPRESENTABLE: a note is a {key, text} pair, dismissal is a set of
# dismissed keys, and a key that leaves the candidate set is forgotten.
# These clauses are positive counts (MIT-QML-08), so they cannot pass on an
# absent, stubbed or renamed file.
echo "== FR-28 / ADR-018 keyed banner notes =="
bn="$qml/components/BannerNotes.qml"
mainp="$qml/pages/MainPage.qml"
detailp="$qml/pages/DetailPage.qml"

for f in "$bn" "$mainp" "$detailp"; do
  if [ ! -f "$f" ]; then
    echo "FAIL: FR-28 -- ${f#$root/} is missing; every clause below would pass vacuously"
    fail=1
  fi
done

# The three deleted names must be gone from the WHOLE tree. A flag that
# survives anywhere is the shape of the defect coming back.
for needle in '_bannerText' 'errorDismissed' 'storageResetDismissed'; do
  h="$(hits_in_qml "$needle")"
  if [ -n "$h" ]; then
    echo "FAIL: FR-28/ADR-018 -- '$needle' still exists in qml/; the four notes are keyed showings now,"
    echo "      and a page-side dismissal flag is precisely what BUG-09 was"
    printf '%s\n' "$h" | sed 's|^|  |'
    fail=1
  fi
done

if [ -f "$bn" ]; then
  # Silica-free by design: that is what lets tst_bannernotes load the REAL
  # file from disk into a real QQmlEngine with no stub module at all.
  bn_imports="$(strip_comments "$bn" | grep -nE '^[[:space:]]*import ' | sed 's/^[0-9]*://' | sed 's/[[:space:]]*$//')"
  if [ "$bn_imports" != "import QtQuick 2.0" ]; then
    echo "FAIL: FR-28 -- BannerNotes.qml must import exactly 'import QtQuick 2.0' and nothing else"
    echo "      (it is engine-loaded by tst_bannernotes without any stub module). Found:"
    printf '%s\n' "$bn_imports" | sed 's|^|        |'
    fail=1
  fi
  c4_expect "$(c4_count_re "$bn" '^[[:space:]]*QtObject[[:space:]]*\{')" 1 \
    "FR-28 -- BannerNotes.qml must be a QtObject (it renders nothing, NG-38)"
  c4_expect "$(c4_count_re "$bn" 'Timer[[:space:]]*\{')" 0 \
    "MIT-POL-01 -- BannerNotes.qml must declare no Timer"
  c4_expect "$(c4_count_fx "$bn" 'console.')" 0 \
    "MIT-LOG-03(f) -- BannerNotes.qml must contain no console.* call"
  # AC-12.15: a note cannot enter the candidate list without a key, and the
  # candidate table is the ONLY place notes are listed.
  #
  # RELATIONAL, on purpose (stage-5 fix). Counting '"key":' == 4 alone is
  # BACKWARDS as a guard: adding a fifth note WITH a key trips it (correct),
  # but adding a fifth note WITHOUT a key leaves the count at 4 and the gate
  # PASSES -- green-lighting precisely the keyless note AC-12.15 exists to
  # make unrepresentable. So the number of candidate pushes and the number of
  # keys must be EQUAL as well as both being 4. The previous second clause
  # counted 'cands.push', a token that belongs to CoverPage.qml and can never
  # occur in this file: an absence count with no paired positive, which is
  # the MIT-QML-08 failure mode verbatim.
  bn_push="$(c4_count_fx "$bn" '.push({')"
  bn_key="$(c4_count_fx "$bn" '"key":')"
  c4_expect "$bn_push" 4 \
    "AC-12.15 -- BannerNotes.qml's candidate table must hold exactly the four notes (NG-46)"
  c4_expect "$bn_key" 4 \
    "AC-12.15 -- BannerNotes.qml's candidate table must give every entry a key"
  if [ "$bn_push" != "$bn_key" ]; then
    echo "FAIL: AC-12.15 -- BannerNotes.qml pushes $bn_push candidate(s) but supplies $bn_key key(s);"
    echo "      a note without a key cannot be dismissed as a SHOWING and re-opens BUG-09"
    fail=1
  fi
fi

if [ -f "$mainp" ]; then
  c4_expect "$(c4_count_re "$mainp" '(^|[^A-Za-z0-9_])BannerNotes[[:space:]]*\{')" 1 \
    "FR-28 -- MainPage.qml must declare exactly one BannerNotes block"
  c4_expect "$(c4_count_fx "$mainp" 'message: notes.text')" 1 \
    "FR-28 -- MainPage.qml's StatusBanner must take its message from the keyed selector, exactly once"
  c4_expect "$(c4_count_fx "$mainp" 'notes.dismissCurrent()')" 1 \
    "AC-12.12 -- Dismiss must record the key of the showing ON SCREEN, on exactly one line"
fi
# BannerNotes is instantiated by MainPage and by nothing else.
bn_hosts="$(while IFS= read -r f; do
  if [ "$(c4_count_re "$f" '(^|[^A-Za-z0-9_])BannerNotes[[:space:]]*\{')" != "0" ]; then echo "${f#$root/}"; fi
done < <(find "$qml" -name '*.qml') | sort)"
if [ "$bn_hosts" != "qml/pages/MainPage.qml" ]; then
  echo "FAIL: FR-28 -- BannerNotes { } is declared in {$(printf '%s ' $bn_hosts)}; exactly MainPage.qml is expected"
  fail=1
fi
# dismissError() clears the C++ source; it belongs to the error showing only.
de_hosts="$(while IFS= read -r f; do
  n="$(c4_count_fx "$f" 'ToiletSearch.dismissError()')"
  [ "$n" = "0" ] || echo "${f#$root/}:$n"
done < <(find "$qml" -name '*.qml') | sort)"
if [ "$de_hosts" != "qml/pages/MainPage.qml:1" ]; then
  echo "FAIL: FR-28 -- ToiletSearch.dismissError() must appear exactly once in qml/, inside MainPage.qml;"
  echo "      found: ${de_hosts:-<nowhere>}"
  fail=1
fi
# DetailPage is the single-source REFERENCE shape the fix generalises. It is
# byte-unchanged this cycle, and this clause says so in a way that fails.
if [ -f "$detailp" ]; then
  c4_expect "$(c4_count_fx "$detailp" 'message: page.localMessage')" 1 \
    "FR-28 -- DetailPage.qml's StatusBanner must keep the single-source reference shape (one source, source cleared)"
fi

# ---- BUG-10 / AC-12.17a(3) / NG-45: recovery only while the page is on
#      screen. Declarative page-status binding, no handler, no invokable.
echo "== FR-29 / ADR-019 tile recovery is page-active-gated =="
pa_hosts="$(while IFS= read -r f; do
  n="$(c4_count_fx "$f" 'pageActive')"
  [ "$n" = "0" ] || echo "${f#$root/}:$n"
done < <(find "$qml" -name '*.qml') | sort | tr '\n' ' ' | sed 's/ *$//')"
pa_want='qml/components/MapTileGrid.qml:4 qml/components/MapView.qml:3 qml/pages/MapPage.qml:1'
if [ "$pa_hosts" != "$pa_want" ]; then
  echo "FAIL: FR-29/NG-45 -- 'pageActive' must appear in exactly three files with these line counts:"
  echo "        $pa_want"
  echo "      found:"
  echo "        ${pa_hosts:-<nowhere>}"
  echo "      MapPage.qml   1: the declarative binding from its own page.status."
  echo "      MapView.qml   3: the root declaration plus one pass-through to EACH of the two grids"
  echo "                      (a pass-through lost on either grid is a half-gated map)."
  echo "      MapTileGrid   4: the root declaration; the read in onRetryGenerationChanged; the"
  echo "                      _pageActive mirror declaration; and the read in its change handler."
  fail=1
fi
if [ -f "$qml/pages/MapPage.qml" ]; then
  c4_expect "$(c4_count_fx "$qml/pages/MapPage.qml" 'pageActive: page.status === PageStatus.Active')" 1 \
    "AC-12.17a(3) -- MapPage must bind pageActive to its own page status, declaratively, exactly once"
fi
if [ -f "$qml/components/MapTileGrid.qml" ]; then
  # The generation bump must be gated. Checked structurally: the
  # onRetryGenerationChanged block names root.pageActive.
  rg="$(strip_comments "$qml/components/MapTileGrid.qml" | awk '
    /onRetryGenerationChanged[[:space:]]*:/ { depth = 1; print; next }
    depth > 0 {
      print
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) exit
    }')"
  if ! printf '%s\n' "$rg" | grep -q 'root\.pageActive'; then
    echo "FAIL: FR-29/NG-45 -- MapTileGrid's onRetryGenerationChanged does not consult root.pageActive;"
    echo "      a tileRetryGeneration bump would reload tiles on a MapPage sitting under another page"
    fail=1
  fi
  # ...and so must the SECOND gated handler. Without this, the only thing
  # forcing on_PageActiveChanged to consult _pageActive is the pageActive
  # line count, which a reader can satisfy while dropping the conjunct.
  pa="$(strip_comments "$qml/components/MapTileGrid.qml" | awk '
    /on_PageActiveChanged[[:space:]]*:/ { depth = 1; print; next }
    depth > 0 {
      print
      n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
      depth += n - m
      if (depth <= 0) exit
    }')"
  if [ -z "$pa" ]; then
    echo "FAIL: FR-29/NG-45 -- MapTileGrid.qml has no on_PageActiveChanged handler; a generation bump"
    echo "      that arrived while the page was covered would never be acted on (BUG-10 for that case)"
    fail=1
  elif ! printf '%s\n' "$pa" | grep -q '_pageActive'; then
    echo "FAIL: FR-29/NG-45 -- MapTileGrid's on_PageActiveChanged does not consult _pageActive;"
    echo "      it would reload tiles on a page that has just gone INACTIVE, which is NG-45 exactly"
    fail=1
  fi
  # MIT-POL-05: page activation is not a new viewport, so this handler must
  # NOT restore the per-viewport retry budget (stage-5 finding).
  if printf '%s\n' "$pa" | grep -q 'retriesLeft'; then
    echo "FAIL: MIT-POL-05 -- MapTileGrid's on_PageActiveChanged writes retriesLeft; page activation is"
    echo "      not a new viewport and must not hand out a second attempt. reload() alone recovers."
    fail=1
  fi
  # MIT-POL-01: the 4 s retryTimer is the map's ONLY timer here and stays.
  c4_expect "$(c4_count_re "$qml/components/MapTileGrid.qml" 'Timer[[:space:]]*\{')" 1 \
    "MIT-POL-01 -- MapTileGrid.qml must keep exactly its one existing retryTimer; no timer is added this cycle"
fi

# ======================================================================
# CYCLE 6 (BUG-11, US-15): the search-outcome note, and the honesty
# condition on the map's empty claim.
# ======================================================================
#
# MIT-QML-11 -- THE NOTE IS NON-INTERACTIVE BY CONSTRUCTION, AND THAT IS THE
# LOAD-BEARING PROPERTY. Item, Rectangle and Text accept no mouse events in
# QtQuick, so the note consumes ZERO input area: it cannot capture the ODbL
# badge's taps (AC-13.3a's INPUT limb) even if it overlapped it, and it adds
# 0 to the AC-10.9a/NFR-16 chrome-INERT budget. That is how the input limb
# has to be closed, because BUG-03 is this project's recorded defect in
# exactly that limb -- Silica injecting a tap-receiving sibling at runtime,
# AFTER the declared children and at the same stacking level -- and a `z`
# claim did not survive it.
echo "== MIT-QML-11 / ADR-021 the search-outcome note =="
son="$qml/components/SearchOutcomeNote.qml"
# (e) EXISTENCE FIRST (MIT-QML-08(e)): every zero-count below would pass
#     vacuously on an absent file, and the note IS the cycle-6 surface.
if [ ! -f "$son" ]; then
  echo "FAIL: MIT-QML-11 -- qml/components/SearchOutcomeNote.qml does not exist. This gate checks the"
  echo "      properties of the BUG-11 surface; its absence is a FAIL, never a skip."
  fail=1
else
  # (a) The six zero-counts. MIT-QML-13(c) RAW SITE, chosen: a token in a
  #     comment would be a claim the file no longer holds, and this file's
  #     whole value is that the claim and the code agree.
  for _tok_re in 'MouseArea' 'BackgroundItem' 'Button[[:space:]]*\{' 'onClicked' '^[[:space:]]*z[[:space:]]*:' 'Timer[[:space:]]*\{'; do
    c4_expect "$(grep -cE "$_tok_re" "$son" || true)" 0 \
      "MIT-QML-11(a) -- SearchOutcomeNote.qml must contain zero '$_tok_re'; it is non-interactive and non-restacking BY CONSTRUCTION (AC-13.3a input limb, BUG-03's class)"
  done
  # (a) AC-13.42, source-form half: the note renders its FOUR strings
  #     VERBATIM (ADR-032 §2 added the saved-results qualifier between the
  #     message and the wait text; ADR-057 added the DECLINE STATEMENT at
  #     rank 2. Both new slots are a LABEL, not a COMPUTATION, so AC-13.42 is
  #     untouched by either and this zero-count is unchanged). No arithmetic,
  #     no /60, no rounding, no second unit -- the
  #     remaining time has exactly ONE source, SearchController::retryWaitText().
  for _tok in 'Math.' 'ClockService' 'retryAvailableAtUtc'; do
    c4_expect "$(grep -cF -- "$_tok" "$son" || true)" 0 \
      "AC-13.42 -- SearchOutcomeNote.qml must name '$_tok' zero times; a surface that can compute a remaining time is a second renderer of a quantity that already disagreed with itself three ways (BUG-12)"
  done
  # (a) The two exact counts (MIT-QML-01's positive-count idiom). BOTH MOVED
  #     2 -> 3 IN CYCLE 7 BY ADR-032 §2: half B of the split sentence ("Showing
  #     saved results") is a THIRD INDEPENDENTLY-VISIBLE SLOT between the
  #     message and the wait text, not a second use of waitText, which has
  #     exactly one owner (retryWaitText, AC-13.42). The count is named rather
  #     than made a lower bound so that DELETING a slot is as loud as
  #     adding one: AC-14.5a says half A and half B ship together or
  #     neither does, and on the map half B has exactly one renderer.
  #     BOTH MOVED 3 -> 4 IN CYCLE 11 BY ADR-057: the DECLINE STATEMENT
  #     (`outcomeText`; it was `actionText` for part of cycle 11 and was
  #     renamed under C10 because StatusBanner.actionText and Silica
  #     EmptyState's actionText are BUTTON CAPTIONS and this is a SENTENCE
  #     that names no control) is a FOURTH INDEPENDENTLY-VISIBLE SLOT at
  #     rank 2,
  #     between the message and the qualifier -- "what your last tap did" is
  #     a different fact with a different lifetime from "what state the app is
  #     in", "what our result set is" and "how long the host asked us to
  #     wait", and two facts in one slot is the defect BUG-17 IS. Deleting it
  #     deletes the only legible answer a DECLINED "Search here" has
  #     (BUG-29(a)), so the count is named here too.
  c4_expect "$(c4_count_re "$son" 'Label[[:space:]]*\{')" 4 \
    "AC-13.7 -- SearchOutcomeNote.qml must carry exactly four Label blocks (the message, the DECLINE STATEMENT of ADR-057, the SAVED-RESULTS QUALIFIER of ADR-032 §2 half B, and the wait text)"
  c4_expect "$(c4_count_fx "$son" 'textFormat: Text.PlainText')" 4 \
    "MIT-QML-01 -- every Label in SearchOutcomeNote.qml must set textFormat explicitly (four Labels, four textFormats: the message, the decline statement, the saved-results qualifier and the wait text)"
  # (a) The import list is EXACTLY QtQuick + Silica. Deliberately NOT
  #     harbour.sailtoilet 1.0: with no access to a registered singleton the
  #     note can hold no binding on one and cannot become a second decider.
  son_imports="$(strip_comments "$son" | grep -E '^[[:space:]]*import[[:space:]]' \
                 | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' | sort | tr '\n' '|' | sed 's/|$//')"
  if [ "$son_imports" != "import QtQuick 2.0|import Sailfish.Silica 1.0" ]; then
    echo "FAIL: MIT-QML-11(a) -- SearchOutcomeNote.qml's import list must be exactly"
    echo "        'import QtQuick 2.0' + 'import Sailfish.Silica 1.0'"
    echo "      found: ${son_imports:-<none>}"
    echo "      Importing harbour.sailtoilet 1.0 would let the note bind a registered singleton and"
    echo "      become a second decider; it takes both strings from its caller instead."
    fail=1
  fi
  # (d) T-Q30 + MIT-QML-15(a) -- the note is visible whenever there is
  #     ANYTHING to say, AND THE TERMS ARE COUNTED POSITIVELY.
  #
  #     WHY THE CLAUSE THAT STOOD HERE WAS REPLACED RATHER THAN EXTENDED. It
  #     read the FIRST `visible:` LINE and asked only that it NAME `message`
  #     and `waitText`. The three-term form passes that test -- and so does
  #     the TWO-TERM form, which is the exact regression MIT-QML-15(a) exists
  #     to catch. A rule that cannot tell the two apart is not evidence about
  #     either. The count is therefore POSITIVE: exactly three distinct terms,
  #     each compared against "".
  #
  #     AND IT IS READ AS A STATEMENT, NOT AS A LINE (MIT-QML-13(d)). The old
  #     `grep '^ *visible:' | head -1` idiom switched itself off the moment
  #     anyone reformatted the disjunction across three lines -- one `git
  #     commit` of whitespace and the rule would have passed on anything. The
  #     accumulator below starts at the first `visible:` and runs to the next
  #     BINDING TARGET or brace, so the same statement reads the same however
  #     it is wrapped. A rule a reformat can disable is not a rule.
  #
  #     WHAT THIS INSTRUMENT CANNOT SEE, stated because MIT-QML-15(1) demands
  #     that stage 6 say which of two forms it used. (1) PREFERS a real
  #     QQmlEngine case of the tst_bannernotes/tst_positiondemand shape --
  #     construct message === "" && waitText === "" && savedText !== "" and
  #     assert the root is VISIBLE and the saved Label RENDERED. That is not
  #     available here: SearchOutcomeNote.qml imports Sailfish.Silica 1.0,
  #     which cannot be loaded off-device, so `Label` alone makes the
  #     component uncreatable on the host. THIS POSITIVE-COUNT GATE IS THE
  #     FALLBACK (1) NAMES, and its limit is the limit of every rule in this
  #     file: IT PROVES A SOURCE-FORM RELATION, NEVER THAT ANYTHING IS
  #     PAINTED. It cannot evaluate the expression, cannot show the root
  #     visible in any state, and cannot show one glyph of `savedText` on a
  #     screen. Only AC-13.3a's device photograph does that -- the same split
  #     MIT-QML-07(g) states for the ODbL badge.
  #     TWO CHANGES CYCLE 7 STAGE 5 FORCED. THEY ARE NOT THE SAME KIND OF
  #     CHANGE AND THE DIFFERENCE IS STATED RATHER THAN BLURRED: (ii) CLOSES
  #     A MEASURED EVASION; (i) IS A HARDENING WITH NO MEASURED EXPLOIT.
  #
  #     (i) THE ACCUMULATOR IS ANCHORED TO THE ROOT. It used to start at the
  #     FIRST `visible:` ANYWHERE IN THE FILE. This component has four: the
  #     root's own and one on each of the three Labels, which name
  #     `root.message`, `root.savedText` and `root.waitText` respectively.
  #     WHAT WAS *NOT* WRONG, measured rather than assumed: with the root's
  #     binding deleted, the old extractor reads the FIRST CHILD's
  #     `visible: root.message !== ""` -- measured, one term -- so it FAILED --
  #     fail-closed, by accident of what the children happen to bind. That is
  #     a property of those three Labels, not of the rule, and a rule whose
  #     subject is "the ROOT's visible" must not be measured on whichever
  #     `visible:` sorts first. Depth is counted from the first brace in the
  #     stripped file and only a `visible:` at DEPTH 1 -- the root element's
  #     own body -- is read.
  #
  #     (ii) THE STATEMENT MUST *BE* THE DISJUNCTION, NOT MERELY CONTAIN IT,
  #     AND THIS ONE IS MEASURED. Counting terms and operators is satisfied by
  #         visible: message !== "" || savedText !== "" || waitText !== "" ? notThere : false
  #     -- three terms, two `||`, zero `&&`, gate at exit 0, NO DECOY AND NO
  #     DELETED TERM. `||` binds tighter than `?:`, so the whole disjunction
  #     is computed and then THROWN AWAY: what decides `visible` is the
  #     ternary, whose true-branch names an identifier that does not exist.
  #     (What the engine then does with the ReferenceError is beside the
  #     point and is NOT asserted here -- the finding is that three terms and
  #     two ORs are present and DECIDE NOTHING.) So the counts are now
  #     followed by a RESIDUE test: delete the three matched terms, the
  #     `||`s, any parentheses and all whitespace from the statement, and
  #     what is left must be EMPTY. A ternary, a function call, a negation, a
  #     fourth operand or an `&&` all leave residue. Parentheses are
  #     permitted so that a legal re-bracketing of the same disjunction does
  #     not fail for the wrong reason; anything INSIDE them that is not a
  #     term still leaves its own residue.
  #
  #     WHAT THIS STILL CANNOT SEE, stated rather than left to be found: the
  #     root's binding written as `visible` on one line and `: <expr>` on the
  #     next is not located at all -- which yields NO statement, zero terms
  #     and a FAIL. That is the fail-CLOSED direction, and it is the reason
  #     the locator is left line-scoped here while the STATEMENT it collects
  #     is not.
  son_vis="$(strip_comments "$son" | awk '
      {
        ln = $0
        if (!started) {
          if (depth == 1 && ln ~ /^[[:space:]]*visible[[:space:]]*:/) {
            started = 1
            rest = ln
            sub(/^[[:space:]]*visible[[:space:]]*:/, "", rest)
            buf = rest
            if (ln ~ /[{}]/) exit
            next
          }
        } else {
          # Stop at the next BINDING TARGET (`name:`, `property T name:`) or
          # at any brace: either ends the statement. A continuation of the
          # disjunction is neither, so a two- or three-line wrap accumulates.
          if (ln ~ /^[[:space:]]*(readonly[[:space:]]+)?(property[[:space:]]+[A-Za-z_][A-Za-z0-9_<>]*[[:space:]]+)?[A-Za-z_][A-Za-z0-9_.]*[[:space:]]*:/) exit
          if (ln ~ /[{}]/) exit
          buf = buf " " ln
          next
        }
        t = ln; o = gsub(/[{]/, "&", t)
        t = ln; c = gsub(/[}]/, "&", t)
        depth += o - c
      }
      # awk runs END after exit, so the statement is emitted HERE and only
      # here -- printing it at each exit point as well would double it, and a
      # doubled statement reads as six terms and four ||, i.e. a FAIL for a
      # reason that is not in the source.
      END { if (started) { sub(/[ \t]+$/, "", buf); print buf } }')"
  son_terms="$(printf '%s\n' "$son_vis" \
               | grep -oE '(root\.)?[A-Za-z_][A-Za-z0-9_.]*[[:space:]]*!==?[[:space:]]*""' \
               | sed 's/[[:space:]]*!==*[[:space:]]*""$//; s/^root\.//')"
  son_term_n="$(printf '%s\n' "$son_terms" | grep -c . || true)"
  son_term_set="$(printf '%s\n' "$son_terms" | grep . | LC_ALL=C sort -u | tr '\n' '|' | sed 's/|$//')"
  son_or_n="$(printf '%s' "$son_vis" | grep -oF '||' | grep -c . || true)"
  son_and_n="$(printf '%s' "$son_vis" | grep -oF '&&' | grep -c . || true)"
  # THE RESIDUE. Everything the rule accounts for is deleted; anything left
  # is something the rule did NOT account for, and on a binding that decides
  # whether a required sentence is ever painted, that is a FAIL.
  son_residue="$(printf '%s' "$son_vis" \
                 | sed -E 's/(root\.)?[A-Za-z_][A-Za-z0-9_.]*[[:space:]]*!==?[[:space:]]*""/ /g' \
                 | sed -e 's/||/ /g' -e 's/[()]/ /g' \
                 | tr -d '[:space:]')"
  if [ "$son_term_n" != "4" ] || [ "$son_term_set" != "message|outcomeText|savedText|waitText" ] \
     || [ "$son_or_n" != "3" ] || [ "$son_and_n" != "0" ] || [ -n "$son_residue" ]; then
    echo "FAIL: MIT-QML-11(d)/T-Q30 + MIT-QML-15(a) -- SearchOutcomeNote's root 'visible:' must be a"
    echo "      DISJUNCTION OF EXACTLY FOUR DISTINCT TERMS, each compared against \"\", AND OF"
    echo "      NOTHING ELSE. Measured at DEPTH 1 (the root's own body) on the accumulated"
    echo "      STATEMENT, not on a line and not on a child Label's binding:"
    echo "        terms: $son_term_n, distinct: {${son_term_set:-<none>}}, '||': $son_or_n, '&&': $son_and_n"
    echo "        statement: ${son_vis:-<no visible: binding at depth 1>}"
    echo "        residue after removing the terms, the '||'s and any parentheses: '${son_residue}'"
    echo "      A NON-EMPTY RESIDUE IS A FAIL ON ITS OWN. The counts alone are satisfied by"
    echo "        visible: message !== \"\" || outcomeText !== \"\" || savedText !== \"\" || waitText !== \"\" ? notThere : false"
    echo "      -- four terms, three '||', no '&&' -- in which '||' binds tighter than '?:', so the"
    echo "      whole disjunction is computed and thrown away and an identifier that does not exist"
    echo "      decides the binding instead. Four terms present, deciding nothing, no decoy and no"
    echo "      deleted term needed."
    echo "      TWO REASONS, AND BOTH ARE LOAD-BEARING."
    echo "      T-Q30: a dismissal binds to the SHOWING it dismissed (ADR-018). dismissError() sets"
    echo "      m_lastErrorClass = -1 and deliberately KEEPS the deadline, so one Dismiss on MainPage"
    echo "      empties lastErrorText on EVERY surface while retryPending stays true. The map's note is"
    echo "      a different showing on a different surface the user has never dismissed; without the"
    echo "      disjunction the map's three query controls sit disabled by AC-13.6a with nothing on"
    echo "      screen saying why, and the path that used to re-assert the text is unreachable BECAUSE"
    echo "      the control is disabled. The wait text alone is a true and sufficient statement."
    echo "      MIT-QML-15(a): the THIRD term is a REQUIREMENT, not a tidy-up. After the BUG-17"
    echo "      recovery clear WITH ROWS ON SCREEN, 'message' is \"\" (MapPage's NotSearched arm"
    echo "      additionally requires ToiletModel.count === 0) and 'waitText' is \"\" (NoRoute/Dns"
    echo "      impose no backoff) -- so on the TWO-TERM expression this root is INVISIBLE and"
    echo "      'savedText' renders NOWHERE. The split would DELETE the saved half from the map"
    echo "      THROUGH THE FIX FOR BUG-17, reaching AC-14.5a's failing state with no symptom anywhere"
    echo "      in the tree. The 'height' binding keys off this 'visible' and moves with it."
    echo "      ADR-057: the FOURTH term is a REQUIREMENT, not a tidy-up, and for the SAME SHAPE OF"
    echo "      REASON. On a DECLINED 'Search here' WITH ROWS ON SCREEN -- the exact state BUG-29(a)"
    echo "      was reported in -- 'message' is \"\" (the state is Ready, and that silence is EARNED:"
    echo "      the markers are the message), 'savedText' is \"\" unless the results are stale-offline"
    echo "      (it needs offlineResults && dataFetchedAtUtc > 0 && count > 0), and 'waitText' is \"\""
    echo "      (a decline imposes NO pause and stamps NO floor, MIT-POL-15(e)). So on the THREE-TERM"
    echo "      expression this root would be INVISIBLE and THE DECLINE SENTENCE WOULD RENDER NOWHERE"
    echo "      -- BUG-29(a) RE-CREATED THROUGH ITS OWN FIX, with the binding present, the string"
    echo "      translated, the enum published and NO SYMPTOM ANYWHERE IN THE TREE. That is the whole"
    echo "      of why the term is counted here and not left to a reviewer's eye."
    fail=1
  fi

  # (g) THE BOUNDARY BETWEEN SLOT 1 AND SLOT 2, PINNED POSITIVELY (G5,
  #     cycle 11). READ THIS BEFORE DELETING THE RULE AS DECORATION.
  #
  #     WHAT WAS MEASURED. Slots 1, 2 and 3 are presented BYTE-IDENTICALLY --
  #     same font.pixelSize, same color, same horizontalAlignment, the same
  #     Theme.paddingSmall / 2 apart -- and with a stale network sentence
  #     standing in `message` and a fresh decline sentence in `outcomeText`
  #     the two render as ONE PARAGRAPH: the decline reads as a CONTINUATION
  #     of the network claim above it. MapPage's own binding block states the
  #     hard falsifier in capitals: NO decline sentence may attribute the
  #     decision to the network, the server, a rate limit, a pause or
  #     connectivity, because none of those is true of it -- the app declined
  #     because it ALREADY HAD the data. The reporting user supplied the
  #     network explanation out of SILENCE; the undivided layout supplies it
  #     out of ADJACENCY, and no wording clause can reach that.
  #     THE CO-OCCURRENCE IS REAL, NOT HYPOTHETICAL: a decline deliberately
  #     neither SETS nor CLEARS an error (MIT-POL-15(e)), so the stale error
  #     and the fresh decline ARE on screen together.
  #
  #     WHY IT IS COUNTED HERE AND NOT LEFT TO A REVIEWER'S EYE: the rule is
  #     INVISIBLE TO EVERY OTHER CLAUSE IN THIS BLOCK. The Label count, the
  #     textFormat count, the disjunction and the slot order are all
  #     unchanged by deleting it -- this file would go on passing at exit 0
  #     with the two sentences fused again. A repair no instrument can see
  #     regress is a repair with a half-life.
  #
  #     WHAT IS PINNED, and each half is separately necessary:
  #     (i)  THE BOUNDARY EXISTS, exactly once, and its condition is the
  #          CONJUNCTION of the two sentences -- it is drawn only where the
  #          ambiguity actually is.
  #     (ii) IT SITS BETWEEN THE TWO, measured by source position against the
  #          slot-1 and slot-2 `text:` bindings. A rule below both, or above
  #          both, separates nothing.
  #     RESIDUAL, stated rather than left to be found: the locator is
  #     LINE-SCOPED, so the conjunction wrapped across two lines is not found
  #     at all -- which yields 0 and FAILS. That is the fail-CLOSED
  #     direction, the same choice the root's `visible:` locator makes.
  son_rule_n="$(strip_comments "$son" \
                | grep -cE 'visible[[:space:]]*:[[:space:]]*root\.message[[:space:]]*!==[[:space:]]*""[[:space:]]*&&[[:space:]]*root\.outcomeText[[:space:]]*!==[[:space:]]*""' \
                || true)"
  c4_expect "${son_rule_n:-0}" 1 \
    "G5/MIT-QML-15(a) -- SearchOutcomeNote.qml must carry exactly ONE boundary between the message and the DECLINE STATEMENT, shown on 'root.message !== \"\" && root.outcomeText !== \"\"' -- i.e. only where the two sentences are on screen together and the decline can be read as a continuation of the network claim. Zero means the two are fused again (the presentation is byte-identical and half a padding apart); two means two deciders of the same boundary"
  son_r_msg="$(strip_comments "$son" | grep -nE '^[[:space:]]*text[[:space:]]*:[[:space:]]*root\.message[[:space:]]*$' | cut -d: -f1 | head -1)"
  son_r_sep="$(strip_comments "$son" | grep -nE 'root\.message[[:space:]]*!==[[:space:]]*""[[:space:]]*&&' | cut -d: -f1 | head -1)"
  son_r_out="$(strip_comments "$son" | grep -nE '^[[:space:]]*text[[:space:]]*:[[:space:]]*root\.outcomeText[[:space:]]*$' | cut -d: -f1 | head -1)"
  if [ -z "$son_r_msg" ] || [ -z "$son_r_sep" ] || [ -z "$son_r_out" ] \
     || [ "$son_r_sep" -le "$son_r_msg" ] || [ "$son_r_sep" -ge "$son_r_out" ]; then
    echo "FAIL: G5/MIT-QML-15(b) -- the boundary must sit BETWEEN slot 1 and slot 2 of"
    echo "      SearchOutcomeNote.qml. Measured on the stripped file: 'text: root.message' at"
    echo "      line ${son_r_msg:-<none>}, the boundary's condition at line ${son_r_sep:-<none>},"
    echo "      'text: root.outcomeText' at line ${son_r_out:-<none>}; strictly increasing required."
    echo "      A rule declared after both sentences, or before both, divides nothing and leaves the"
    echo "      decline reading as a continuation of the network claim -- which is the whole of G5."
    fail=1
  fi

  # (h) THE FORBIDDEN REPAIR, FORBIDDEN BY NAME (MIT-QML-15(a)). The cheap
  #     way to stop the decline reading as a continuation of the error is to
  #     stop rendering it while an error stands -- a `message === ""` conjunct
  #     on slot 2's `visible`, on the root's, or on the caller's binding. It
  #     DELETES the decline sentence in exactly the state the defect was
  #     reported in, and this file's own slot-order comment records that the
  #     co-occurrence is REAL: MIT-POL-15(e) forbids a decline SETTING or
  #     CLEARING an error, so a stale lastErrorText and a fresh decline stand
  #     together by design. EVERY slot in this component is shown on ITS OWN
  #     string being non-empty and on NOTHING ELSE; no slot is ever withdrawn
  #     because a DIFFERENT slot has something to say. `===` is therefore
  #     zero over the whole file: there is no legitimate use of it here today
  #     and the illegitimate one is the defect.
  c4_expect "$(c4_count_fx "$son" '===')" 0 \
    "MIT-QML-15(a)/G5 -- SearchOutcomeNote.qml must contain zero '===': every slot is shown on its OWN string being non-empty and is never withdrawn because ANOTHER slot is speaking. A 'message === \"\"' conjunct would delete the decline sentence in precisely the state BUG-29(a) was reported in -- the layout ambiguity is repaired by the BOUNDARY above, never by silence"
fi

# MIT-QML-11(b)(c) -- the note's HOST. Declaration order, not a z claim.
if [ -f "$mp4" ]; then
  # (b) The note is declared BEFORE AttributionLabel, which still carries its
  #     z: 3 exactly once. With no z of its own the note inherits declaration
  #     order, so it paints and hit-tests BELOW the badge.
  son_ln="$(strip_comments "$mp4" | grep -nE '^[[:space:]]*SearchOutcomeNote[[:space:]]*\{' | cut -d: -f1 | head -1)"
  att_ln="$(strip_comments "$mp4" | grep -nE '^[[:space:]]*AttributionLabel[[:space:]]*\{' | cut -d: -f1 | head -1)"
  if [ -z "$son_ln" ] || [ -z "$att_ln" ]; then
    echo "FAIL: MIT-QML-11(b) -- MapPage.qml must declare both a SearchOutcomeNote block and an"
    echo "      AttributionLabel block (found note at '${son_ln:-none}', attribution at '${att_ln:-none}')"
    fail=1
  elif [ "$son_ln" -ge "$att_ln" ]; then
    echo "FAIL: MIT-QML-11(b)/AC-13.3a -- the SearchOutcomeNote block (line $son_ln) must be declared"
    echo "      BEFORE the AttributionLabel block (line $att_ln). The note declares no z, so its"
    echo "      stacking IS its declaration order; declared after the badge it would paint over a"
    echo "      legal release blocker (CON-04/ODbL)."
    fail=1
  fi
  # (c) The keep-out is CLAMPED. Unclamped, a geometry in which the band and
  #     the badge meet yields a negative bound. "Unreachable on the four
  #     modelled classes" is a reachability argument, not a safety one.
  son_mh="$(strip_comments "$mp4" | grep -E '^[[:space:]]*maxHeight:' | head -1)"
  if ! printf '%s\n' "$son_mh" | grep -qF 'Math.max(0,'; then
    echo "FAIL: MIT-QML-11(c) -- MapPage's SearchOutcomeNote maxHeight must clamp the ODbL keep-out with"
    echo "      Math.max(0, ...). found: ${son_mh:-<no maxHeight binding>}"
    fail=1
  fi
fi

# ======================================================================
# MIT-QML-14 (ADR-033) + MIT-QML-15 (ADR-032) -- THE STATE CONSUMERS AND
# THE NOTE'S THIRD SLOT
# ======================================================================
#
# MIT-QML-11's block above owns the note's OWN properties. This block owns
# the two things cycle 7 added around it: the slot ORDER and the `z` relation
# the third slot made load-bearing (MIT-QML-15(b)(c)), and the totality of
# the two SearchController::State consumers (MIT-QML-14(b)(c)(d)).
#
# WHAT IS DELIBERATELY *NOT* HERE: AN md5/CHECKSUM PIN ON BannerNotes.qml.
# MIT-QML-15(4) asks that the file be "byte-unchanged", and a checksum is the
# obvious way to say so -- and the wrong one. A checksum goes stale on any
# legitimate edit (a typo in a comment, a renamed identifier) and then fails
# LOUDLY FOR THE WRONG REASON, which teaches the next reader to edit the gate
# rather than to look at the code. What the requirement is actually about is
# the PROPERTIES the file carries, and the FR-28 / AC-12.15 block above
# already pins every one of them positively: the four keyed showings, the
# four keys, NG-46's priority order, the sole host, and dismissError()'s sole
# call site. A property pin survives a comment edit and still fails on the
# change that matters. DECIDED, not forgotten.
echo "== MIT-QML-14 / ADR-033 + MIT-QML-15 / ADR-032 state consumers and the third slot =="
q_son="$qml/components/SearchOutcomeNote.qml"
q_mp="$qml/pages/MapPage.qml"
q_cp="$qml/cover/CoverPage.qml"
q_sb="$qml/components/StatusBanner.qml"
q_mn="$qml/pages/MainPage.qml"
q_st="$qml/pages/SettingsPage.qml"
q_dp="$qml/pages/DetailPage.qml"
q_sch="$root/src/search/SearchController.h"

q15_missing=""
for _f in "$q_son" "$q_mp" "$q_cp" "$q_sb" "$q_mn" "$q_st" "$q_dp" "$q_sch"; do
  [ -f "$_f" ] || q15_missing="$q15_missing ${_f#$root/}"
done
if [ -n "$q15_missing" ]; then
  echo "FAIL: MIT-QML-14/-15 (MIT-QML-08(e)) -- file(s) missing:$q15_missing"
  echo "      Every clause below is a count or an order over a NAMED file; on an absent file each"
  echo "      would pass VACUOUSLY. AC-12.5a(4): absence is a FAIL, never a skip."
  fail=1
else

# ---- MIT-QML-15(b): THE SLOT ORDER, PINNED BY SOURCE FORM -------------
#
# The four `text:` bindings in SearchOutcomeNote.qml appear in the order
# root.message, root.outcomeText, root.savedText, root.waitText -- AND THAT IS
# NOT AN AESTHETIC CHOICE. `content` is TOP-anchored and the root sets
# clip: true, so truncation under MapPage's maxHeight clamp is BOTTOM
# truncation (AC-13.44(5) as amended: clipping is permitted, clipping the TOP
# is not) and what survives is always a LEADING PREFIX. The order therefore
# DECIDES WHAT THE CLAMP EATS FIRST: the WAIT countdown, then the
# SAVED-RESULTS qualifier, then the DECLINE STATEMENT, and NEVER the network
# claim in `message` -- the sentence every wording clause in AC-13.15b(3) is
# written about. Three lines made the clamped case likelier than two did, and
# four make it likelier still, which is what moved this from tidy to
# load-bearing and keeps it there.
# WHY `outcomeText` OUTRANKS THE QUALIFIER AND THE COUNTDOWN (cycle 11; the
# position was pinned by implementation-lead, since neither ARCHITECTURE §25.5
# nor ADR-057 pinned it). BUG-29(a)'s deciding acceptance instrument is a
# PHOTOGRAPH AT +2 s that must show the decline statement 5 times out of 5. A
# statement the clamp can eat before the saved-results qualifier and the
# countdown would DEFEAT THAT FIX SILENTLY. `message` still outranks
# everything, for the reason above. The existing three keep their relative
# order, so this is an INSERTION AT RANK 2, NOT A REORDER. The co-occurrence
# is real: a decline deliberately neither SETS nor CLEARS an error
# (MIT-POL-15(e)), so a stale lastErrorText and a fresh outcomeText can be on
# screen together and the clamp is then deciding between them.
# READ AS STATEMENTS, NOT AS LINES (MIT-QML-13(d)), for the same reason the
# root's `visible:` above is: `text:` with its value on the NEXT line is the
# same binding, and a rule that reads only the `text:` line would report an
# empty slot -- failing for the wrong reason on a legal reformat, and passing
# a REORDER that came with one.
son_text_order="$(strip_comments "$q_son" | awk '
    /^[[:space:]]*text[[:space:]]*:/ {
      rest = $0
      sub(/^[[:space:]]*text[[:space:]]*:/, "", rest)
      sub(/^[ \t]+/, "", rest); sub(/[ \t]+$/, "", rest)
      if (rest == "") { pending = 1; next }
      print rest; next
    }
    pending {
      r = $0; sub(/^[ \t]+/, "", r); sub(/[ \t]+$/, "", r)
      if (r != "") { print r; pending = 0 }
    }' | tr '\n' '|' | sed 's/|$//')"
if [ "$son_text_order" != "root.message|root.outcomeText|root.savedText|root.waitText" ]; then
  echo "FAIL: MIT-QML-15(b) -- SearchOutcomeNote.qml's four 'text:' bindings must appear in the"
  echo "      order root.message, root.outcomeText, root.savedText, root.waitText."
  echo "      found: ${son_text_order:-<none>}"
  echo "      'content' is TOP-anchored with clip: true, so truncation under MapPage's maxHeight"
  echo "      clamp is BOTTOM truncation (AC-13.44(5) as amended -- clipping is permitted, clipping"
  echo "      the TOP is not) and what survives is always a LEADING PREFIX. The order is therefore"
  echo "      the decision about WHAT IS LOST FIRST when the clamp bites: the WAIT countdown, then"
  echo "      the SAVED-RESULTS qualifier, then the DECLINE STATEMENT, and NEVER the network claim"
  echo "      in 'message', which is the sentence every wording clause in AC-13.15b(3) is written"
  echo "      about. Reordering this Column for aesthetic reasons changes which true sentence the"
  echo "      user stops seeing."
  echo "      'outcomeText' OUTRANKS THE QUALIFIER AND THE COUNTDOWN ON PURPOSE (ADR-057): BUG-29(a)"
  echo "      is accepted by a PHOTOGRAPH AT +2 s that must show the decline statement 5 times out"
  echo "      of 5, and a sentence the clamp can eat before those two would defeat that fix"
  echo "      SILENTLY -- green here, absent on the device. 'message' still outranks everything."
  fail=1
fi
# The other half of the same property: the truncation has to stay at the
# BOTTOM. verticalCenter would cut equal amounts off both ends and `bottom`
# would cut the top, and either defeats the leading-prefix property the order
# above is built on. Forbidden BY NAME, and counted over the WHOLE stripped
# file rather than only inside `anchors {` -- `anchors.verticalCenter:` is the
# same anchor spelled another way, and a rule defeated by a spelling is not a
# rule.
for _anc in 'verticalCenter' 'bottom'; do
  _ancn="$(c4_count_re "$q_son" "$_anc")"
  if [ "${_ancn:-x}" != "0" ]; then
    echo "FAIL: MIT-QML-15(b)/AC-13.44(5) -- SearchOutcomeNote.qml names '$_anc' $_ancn time(s);"
    echo "      exactly 0 required. 'content' must stay TOP-anchored: with clip: true and the"
    echo "      maxHeight clamp both in force, verticalCenter cuts equal amounts off BOTH ends and"
    echo "      'bottom' cuts the TOP, so an overflowing note would start mid-word and the"
    echo "      leading-prefix property MIT-QML-15(b)'s order depends on would be defeated by the"
    echo "      truncation rather than governed by it. Clipping is permitted; clipping the TOP is not."
    fail=1
  fi
done

# ---- MIT-QML-15(c): THE `z` RELATION, PINNED POSITIVELY, BOTH HALVES ---
#
# READ THIS BEFORE DECIDING THE RULE IS REDUNDANT WITH MIT-QML-07(a). That
# clause pins the z SET to {1,2,3} one each, and pins the attribution's to 3.
# Neither of those is the property that protects the badge here.
#
# The note's OWN bottom edge is content-count-invariant -- maxHeight clamps
# the Item and clip: true makes overflow invisible -- so an Nth CHILD cannot
# move it by one pixel. (It said "a THIRD Label" until cycle 11 and that count
# was stale twice over: ADR-057 made the decline statement a FOURTH Label, and
# G5's boundary rule is a fifth child that is not a Label at all. The bound
# never contained a term for either, which is exactly why the count could go
# stale without the argument going wrong -- so the count is removed from the
# sentence rather than bumped again.)
# BUT noMarkersLabel is anchored to searchNote.bottom,
# and the AC-4.5 tile-failure label to noMarkersLabel.bottom OR
# searchNote.bottom, and THAT CHAIN HAS NO CLAMP AND NO KEEP-OUT. The
# co-occurrence is certain rather than hypothetical: savedText requires
# offlineResults && count > 0 and the tile label requires tilesOffline ||
# tilesBlocked, and BOTH ARE TRUE in the offline state the defect was
# photographed in. So what protects CON-04/ODbL -- A LEGAL RELEASE BLOCKER --
# is the `z` ORDERING, NOT THE GEOMETRY, and the accepted residual is that THE
# TILE-FAILURE SENTENCE, NOT THE BADGE, is what can become unreadable where
# the two meet.
#
# MIT-QML-15(c) allows either branch: an attribution.y keep-out on the chain,
# or a POSITIVE z pin. THE z PIN IS THE BRANCH THAT WAS TAKEN, and MapPage.qml
# records that choice in its own source. This is the instrument for it, and it
# is BOTH-HALVES-POSITIVE on purpose: last-declared alone is satisfiable by a
# tree in which something below carries a higher z, and highest-z alone is
# satisfiable by a tree in which a later sibling ties it and wins on
# declaration order. Either half alone is satisfiable BY A TREE IN WHICH THE
# BADGE IS COVERED.
#
# ---- AND BOTH HALVES WERE COVERABLE. TWO MEASURED EVASIONS, TWO FIXES ----
#
# (i) THE BRACE ON THE NEXT LINE. `^ *[A-Z][A-Za-z0-9_]* *{` does not match
#     an element written
#         Rectangle
#         {
#     which QML accepts. MEASURED: an opaque Rectangle with
#     `anchors.fill: parent`, written that way and appended AFTER
#     AttributionLabel, left HALF 1 still reporting AttributionLabel as the
#     last-declared element while the badge was painted over. Exit 0. The
#     locator below therefore accepts the Allman form: a lone capitalised type
#     name whose NEXT non-blank line begins with `{`. A false positive here is
#     fail-CLOSED (it names some other element as last-declared and FAILS), so
#     the widening cannot hide anything.
#
# (ii) A `z:` HIDDEN BEHIND A `//` INSIDE A STRING LITERAL. strip_comments()
#     is a character scanner for COMMENTS and tracks NO literal state -- that
#     is recorded in its own header and it is correct for its corpus -- so on
#         property string iconHint: "image://theme/icon-m-about"; z: 9
#     it truncates at the `//` OF THE URL SCHEME and the `z: 9` is simply gone.
#     Stage 5 put that line on the note and HALF 2 went on reporting the
#     attribution's z: 3 as the file maximum. Exit 0, badge covered.
#     strip_comments() IS NOT CHANGED: it is byte-pinned by MIT-QML-13(b2) and
#     every other rule in this file reads the tree through it. Instead this
#     clause -- and ONLY this clause -- reads MapPage.qml through a LOCAL
#     literal-aware pass, q15_litstrip(), whose one difference is that a `//`
#     or `/*` INSIDE a string or character literal is not a comment.
#     ITS OWN INVARIANT IS ASSERTED BEFORE IT IS TRUSTED: per line it can only
#     ever keep MORE than strip_comments(), never less, so the line count must
#     match and the character count must not fall. If it ever keeps too much
#     (an unterminated literal), the extra text is COMMENT PROSE -- and this
#     file's comments do spell "z: 3" and "z: 1" -- so that direction produces
#     a FALSE POSITIVE AND A FAIL, never a silence.
#     SCOPE, stated because T-Q40 is open and a general sweep is NOT this
#     change: q15_litstrip() is applied to MapPage.qml inside this clause and
#     nowhere else.
Q15_LITSTRIP_AWK='
    BEGIN { inblk = 0; sq = sprintf("%c", 39) }
    {
      line = $0; out = ""; n = length(line); i = 1; q = ""
      while (i <= n) {
        ch = substr(line, i, 1)
        nx = (i < n) ? substr(line, i + 1, 1) : ""
        if (inblk) {
          if (ch == "*" && nx == "/") { inblk = 0; i += 2 } else { i++ }
          continue
        }
        if (q != "") {
          out = out ch
          if (ch == "\\") { if (i < n) { out = out nx; i += 2 } else { i++ } ; continue }
          if (ch == q) q = ""
          i++
          continue
        }
        if (ch == "\"" || ch == sq) { q = ch; out = out ch; i++; continue }
        if (ch == "/" && nx == "/") break
        if (ch == "/" && nx == "*") { inblk = 1; i += 2; continue }
        out = out ch; i++
      }
      print out
    }'
q15_litstrip() { awk "$Q15_LITSTRIP_AWK" "$1"; }
q15_mp_lit="$(q15_litstrip "$q_mp")"
q15_mp_plain="$(strip_comments "$q_mp")"
q15_lit_l="$(printf '%s\n' "$q15_mp_lit"   | wc -l)"
q15_pln_l="$(printf '%s\n' "$q15_mp_plain" | wc -l)"
q15_lit_c="$(printf '%s\n' "$q15_mp_lit"   | wc -c)"
q15_pln_c="$(printf '%s\n' "$q15_mp_plain" | wc -c)"
if [ "$q15_lit_l" != "$q15_pln_l" ] || [ "$q15_lit_c" -lt "$q15_pln_c" ]; then
  echo "FAIL: MIT-QML-15(c) gate integrity -- the literal-aware read of MapPage.qml does not agree"
  echo "      with strip_comments(): lines $q15_lit_l vs $q15_pln_l, characters $q15_lit_c vs $q15_pln_c."
  echo "      The literal-aware pass differs from strip_comments() in ONE direction only -- a '//'"
  echo "      inside a string is not a comment -- so it must be LINE-FOR-LINE the same length or"
  echo "      LONGER. Fewer lines or fewer characters means the quote tracking is wrong, and every"
  echo "      z this clause reads would then be read through a scanner nobody has checked."
  fail=1
fi
q15_last_decl="$(printf '%s\n' "$q15_mp_lit" | awk '
    {
      ln = $0
      t = ln; sub(/^[[:space:]]+/, "", t); sub(/[[:space:]]+$/, "", t)
      # Resolve a pending Allman-style declaration against THIS line first: a
      # lone capitalised type name is a declaration only if the next non-blank
      # line opens a brace.
      if (pending != "") {
        p = pending; pl = pendln; pending = ""
        if (substr(t, 1, 1) == "{") { last = pl ": " p; next }
      }
      # Every same-line declaration on this line, INCLUDING one that follows a
      # `;` separator; the LAST one on the line wins.
      rest = ln; found = 0
      while (match(rest, /(^|;)[[:space:]]*[A-Z][A-Za-z0-9_.]*[[:space:]]*[{]/) > 0) {
        m = substr(rest, RSTART, RLENGTH)
        sub(/^[^A-Za-z]*/, "", m); sub(/[[:space:]]*[{]$/, "", m)
        cand = m; found = 1
        rest = substr(rest, RSTART + RLENGTH)
      }
      if (found) { last = NR ": " cand; next }
      if (t ~ /^[A-Z][A-Za-z0-9_.]*$/) { pending = t; pendln = NR }
    }
    END { print last }')"
q15_last_type="$(printf '%s' "$q15_last_decl" | sed 's/^[0-9]*:[[:space:]]*//; s/[[:space:]]*$//')"
if [ "$q15_last_type" != "AttributionLabel" ]; then
  echo "FAIL: MIT-QML-15(c), HALF 1 -- AttributionLabel must be the LAST-DECLARED element in"
  echo "      MapPage.qml. Last declaration found: ${q15_last_decl:-<none>}"
  echo "      The note's own bottom edge is content-count-invariant (maxHeight clamps the Item,"
  echo "      clip: true makes overflow invisible), but noMarkersLabel hangs off searchNote.bottom"
  echo "      and the AC-4.5 tile-failure label off noMarkersLabel.bottom OR searchNote.bottom, and"
  echo "      THAT CHAIN HAS NO CLAMP AND NO KEEP-OUT. The co-occurrence is certain in the"
  echo "      photographed offline state (savedText needs offlineResults && count > 0; the tile label"
  echo "      needs tilesOffline || tilesBlocked). What keeps the ODbL badge legible is therefore the"
  echo "      z RELATION, not the geometry -- CON-04/ODbL IS A LEGAL RELEASE BLOCKER. An element"
  echo "      declared after the badge paints over it whenever it ties on z."
  fail=1
fi
# Statement-aware again (MIT-QML-13(d)): `z:` with its value on the next line
# is the same binding, and a line-scoped extraction would simply not see it --
# a FAIL-OPEN, and the cheapest possible way to hide a z: 4 from a gate whose
# whole subject is which element is on top.
# THREE SPLIT FORMS, NOT ONE. The value on the next line was already handled;
# `z` and `:` on separate lines is the same label to the engine and was not;
# and a `z:` after a `;` separator on a shared line was not either. The input
# is therefore split on `;` first -- which can only ever CREATE line starts,
# never remove one, so the transformation is monotone in the safe direction --
# and a lone `z` line is carried forward to the `:` that follows it.
q15_z_values() {
  awk '
    {
      t = $0; sub(/^[ \t]+/, "", t); sub(/[ \t]+$/, "", t)
      if (pending == "value") { if (t != "") { print t; pending = "" } ; next }
      if (pending == "colon") {
        if (t == "") next
        pending = ""
        if (substr(t, 1, 1) == ":") {
          rest = substr(t, 2); sub(/^[ \t]+/, "", rest)
          if (rest == "") pending = "value"; else print rest
          next
        }
      }
      if (t ~ /^z[ \t]*:/) {
        rest = t; sub(/^z[ \t]*:/, "", rest); sub(/^[ \t]+/, "", rest)
        if (rest == "") pending = "value"; else print rest
        next
      }
      if (t == "z") { pending = "colon" }
    }'
}
q15_zs="$(printf '%s\n' "$q15_mp_lit" | tr ';' '\n' | q15_z_values)"
q15_zmax="$(printf '%s\n' "$q15_zs" | grep -E '^-?[0-9]+$' | LC_ALL=C sort -n | tail -1)"
q15_attz="$(block_body_of "$q15_mp_lit" '(^|[^A-Za-z0-9_])AttributionLabel[[:space:]]*[{]' \
            | sed 's/^[0-9]*: //' | tr ';' '\n' | q15_z_values | head -1)"
q15_znonnum="$(printf '%s\n' "$q15_zs" | grep . | grep -vcE '^-?[0-9]+$' || true)"
if [ "$q15_znonnum" != "0" ]; then
  echo "FAIL: MIT-QML-15(c) -- MapPage.qml carries $q15_znonnum 'z:' binding(s) this gate cannot read as"
  echo "      a NUMBER: $(printf '%s' "$q15_zs" | grep -vE '^-?[0-9]+$' | tr '\n' ' ')"
  echo "      A z it cannot read is a z it cannot order, and the whole subject of this clause is"
  echo "      WHICH ELEMENT IS ON TOP OF THE ODbL BADGE. Unreadable is a FAIL, never a skip."
  fail=1
fi
if [ -z "$q15_zmax" ] || [ -z "$q15_attz" ] || [ "$q15_attz" != "$q15_zmax" ]; then
  echo "FAIL: MIT-QML-15(c), HALF 2 -- AttributionLabel's z must be the MAXIMUM explicit z in"
  echo "      MapPage.qml. attribution z: ${q15_attz:-<none>}; maximum z in file: ${q15_zmax:-<none>};"
  echo "      all explicit z values: $(printf '%s' "$q15_zs" | tr '\n' ' ')"
  echo "      This is NOT MIT-QML-07(a) restated. That clause pins the z SET to {1,2,3} and the"
  echo "      attribution's value to 3; a fourth element carrying z: 4 fails it for the wrong reason"
  echo "      and a re-numbering that kept the set would not fail it at all. THIS clause pins the"
  echo "      RELATION: the badge is on top of everything that has an explicit z. Together with"
  echo "      HALF 1 (last-declared) that is the both-halves-positive pin MIT-QML-15(c) requires --"
  echo "      either half ALONE is satisfiable by a tree in which the badge is covered."
  echo "      CON-04/ODbL IS A LEGAL RELEASE BLOCKER. The accepted residual of this branch is that"
  echo "      the TILE-FAILURE SENTENCE, not the badge, is what can become unreadable where the"
  echo "      unclamped chain below the note meets the badge -- stated so nobody rediscovers it."
  echo "      NOTHING HERE DISCHARGES B-6: the section-20 ODbL photograph with the badge TAPPED is"
  echo "      still owed, and no source-form relation can stand in for it."
  fail=1
fi

# ---- MIT-QML-14(d): `ToiletSearch.busy` IS ZERO IN THE COVER'S CLOSURE -
#
# Scoped to the cover's IMPORT CLOSURE, not to the directory, through the same
# closure_grep() the MIT-QML-09(b) block uses: a rule that greps qml/cover/
# is walked around by putting the read in a component the cover instantiates,
# which NG-37 forbids. MIT-QML-13(c) RAW SITE, inherited from closure_grep and
# deliberate: a COMMENT naming ToiletSearch.busy on the cover is the shape of
# the edit that restores it.
# TWO PATTERNS, AND THE SECOND IS THE ONE MIT-QML-13(d) FORCES. A grep for
# the exact spelling 'ToiletSearch.busy' cannot see the member access written
# ACROSS TWO LINES -- `ToiletSearch` on one and `.busy` on the next -- which
# QML/JS accepts and which costs one newline to write. '\.busy' catches that
# form; measured over the closure as it stands today it matches NOTHING (the
# BUG-21 post-mortem comment in CoverPage.qml names `busy`, `busy()`,
# `m_client->busy()` and `SearchController::busy()`, none of which contains
# '.busy'), so the pattern adds no false positive and closes the split form.
q14_busy="$( { closure_grep -F 'ToiletSearch.busy'; closure_grep -E '\.busy'; } 2>/dev/null | LC_ALL=C sort -u || true)"
q14_busy_n="$(printf '%s\n' "$q14_busy" | grep -c . || true)"
if [ "$q14_busy_n" != "0" ]; then
  echo "FAIL: MIT-QML-14(d) -- a 'busy' read occurs $q14_busy_n time(s) in the cover's import"
  echo "      closure; exactly 0 required. Occurrences:"
  printf '%s\n' "$q14_busy" | sed 's|^|        |'
  echo "      SearchController::busy() IS THE OVERPASS CLIENT'S busy() (m_client->busy()), and it is"
  echo "      FALSE DURING A CACHE READ and FALSE DURING THE CROSS-THREAD INGEST that follows"
  echo "      onQuerySucceeded() -- which emits requestIngest WITHOUT TOUCHING m_state, so the state"
  echo "      is Querying while busy() is already false for the whole parse and SQLite transaction."
  echo "      Answering with it for a state the chain has failed to name is THE MECHANISM OF BOTH"
  echo "      pre-fix BUG-21 instances: the cover read \"No toilets found\" while the app was reading"
  echo "      the database, AND on the success path of every first search while the answer was being"
  echo "      written to it. busy is a property of the client, not a state. Querying has its own"
  echo "      case instead."
  fail=1
fi

# ---- MIT-QML-14(b)(c): BOTH CONSUMERS ARE TOTAL AND END LOUD ----------
#
# The mechanical half of AC-14.36's census. THE NINE VALUES ARE DERIVED FROM
# src/search/SearchController.h, not from a list in here, so a tenth value
# fails this block BY NAME instead of being quietly ignored -- and the written
# list below exists only to make a DISAGREEMENT between the header and this
# gate loud. If they disagree that is a FAIL to be looked at, never something
# to reconcile by editing the list.
q14_states="$(sed -n '/^[[:space:]]*enum[[:space:]][[:space:]]*State[[:space:]]*{/,/^[[:space:]]*};/p' "$q_sch" \
              | sed 's://.*::' \
              | grep -oE '^[[:space:]]*[A-Z][A-Za-z0-9_]*[[:space:]]*=' \
              | sed 's/[[:space:]=]//g')"
q14_states_sorted="$(printf '%s\n' "$q14_states" | grep . | LC_ALL=C sort | tr '\n' ' ' | sed 's/ *$//')"
q14_states_written="$(printf '%s\n' Idle AcquiringPosition LoadingCache Querying Ready Empty Error NoPosition NotSearched \
                      | LC_ALL=C sort | tr '\n' ' ' | sed 's/ *$//')"
if [ "$q14_states_sorted" != "$q14_states_written" ]; then
  echo "FAIL: MIT-QML-14(b)/AC-14.36 -- SearchController::State and this gate's written census list"
  echo "      DISAGREE. Header says: {$q14_states_sorted}"
  echo "      This gate says:        {$q14_states_written}"
  echo "      DO NOT RECONCILE THIS SILENTLY BY EDITING THE LIST. A value added to the enum is a"
  echo "      value both consumers below must be shown to handle, and a value removed is a cell"
  echo "      whose sentence has to be retired on purpose. Either way the QML is the thing to look"
  echo "      at first; the list here is a tripwire, not the source of truth."
  fail=1
fi

# The terminal statement is located POSITIONALLY: after the switch over
# ToiletSearch.state has CLOSED. Reading "the last return in the block" would
# be satisfied by a return sitting inside the last case arm, which is exactly
# the shape that leaves a tenth State value returning undefined.
q14_terminal() {
  awk '
    {
      ln = $0
      sub(/^[0-9]+:[ \t]?/, "", ln)
      if (!inswitch) {
        if (ln ~ /switch[ \t]*\([ \t]*ToiletSearch\.state[ \t]*\)/) {
          inswitch = 1
          o = gsub(/\{/, "{", ln); c = gsub(/\}/, "}", ln)
          depth = o - c
        }
        next
      }
      if (!closed) {
        o = gsub(/\{/, "{", ln); c = gsub(/\}/, "}", ln)
        depth += o - c
        if (depth <= 0) closed = 1
        next
      }
      if (ln ~ /[^ \t]/ && ln !~ /^[ \t]*[});,]*[ \t]*$/) {
        sub(/^[ \t]+/, "", ln); sub(/[ \t]+$/, "", ln)
        # ACCUMULATE, do not overwrite (MIT-QML-13(d)): a terminal statement
        # wrapped across two lines is ONE statement, and taking only its last
        # line would report half of it. Everything after the switch closes is
        # joined, because the terminal statement is required to be EXACTLY the
        # one return -- a second statement here is a finding, not noise.
        term = (term == "") ? ln : term " " ln
      }
    }
    END {
      if (!inswitch)   print "NO-SWITCH-OVER-ToiletSearch.state"
      else if (!closed) print "SWITCH-NEVER-CLOSED"
      else              print term
    }'
}
# MIT-QML-13(d), THE CASE-LABEL FORM, AND IT IS A REAL FAIL-OPEN CLOSED HERE.
# `case ToiletSearch\n    .Ready:` is ONE case label to the engine -- a member
# access continued onto the next line, which QML/JS accepts -- and a
# line-scoped `case ToiletSearch\.Ready:` grep does not see it. That is the
# cheapest possible way to give Ready a cover arm, or to lose one on the map,
# with this gate green.
#
# THIS IS *NOT* THE BACKSLASH-NEWLINE PRE-PASS THE HEADER OF THIS FILE
# FORBIDS, and the distinction matters. That one would splice lines the ENGINE
# KEEPS APART (QML/JS has no LineContinuation outside a string literal, and
# ASI may put a statement boundary between two physical lines). This folds
# ONLY a line whose first non-blank character is '.', which in ECMAScript
# cannot begin a statement: it is always a continuation of the expression
# above it (or a numeric literal like .5, where folding is harmless). It is
# applied to the two census BODIES only -- never to the whole file, never
# where a line number is printed.
q14_joindots() {
  awk '
    {
      body = $0; sub(/^[0-9]+:[ \t]?/, "", body)
      t = body; sub(/^[ \t]+/, "", t); sub(/[ \t]+$/, "", t)
      if (have && t ~ /^\./) { prev = prev t; next }
      if (have) print prev
      prev = $0; have = 1
    }
    END { if (have) print prev }'
}
# Compared with ALL whitespace removed, so that a legal reformat of the
# terminal statement across two lines is not a FAIL and a CHANGE OF CONTENT
# still is. (Neither expected statement contains whitespace inside its string
# literal, so the normalisation cannot merge two different sentences here.)
q14_squash() { printf '%s' "$1" | tr -d '[:space:]'; }

# ---- MIT-QML-13(d)/(d2): THE PROHIBITION HALF OF THIS CENSUS -----------
#
# AND IT IS A SECOND REAL FAIL-OPEN CLOSED HERE, TWENTY LINES FROM THE FIRST.
# q14_joindots() above closes `case ToiletSearch\n  .Ready:` and is labelled
# as a real fail-open closed. THREE of the four PROHIBITION counts in this
# census -- MapPage's `default:`, CoverPage's `default:` and CoverPage's
# `Ready` zero-count -- were still taken with `grep -c` ONE PHYSICAL LINE AT A
# TIME. (The fourth, MIT-QML-14(d)'s `busy` rule two blocks up, already runs
# TWO patterns for exactly this reason and is not affected.) Stage 5 measured
# the consequence:
#       default
#           : return qsTr("No toilets found")
# restores the BUG-16/BUG-21 fall-through on MapPage with this gate at exit 0.
# `default` and `:` on separate lines are ONE LABEL to the engine, exactly as
# `ToiletSearch` and `.Ready` are one member access. The sibling was closed and
# this one was not, in the same file, in the same block.
#
# THE FIX IS THE SHAPE ALREADY IN THIS FILE, NOT A NEW ONE. MIT-QML-14(d)'s
# `busy` rule two blocks up runs TWO patterns for exactly this reason, and
# strip_c_msites() in the sibling script has matched across newlines since
# cycle 6. Here the census BODY -- which is already brace-delimited and
# already joindots-ed, and over which no line number is ever printed -- is
# flattened to one logical line and the counts are taken as OCCURRENCES
# (grep -o), not as matching LINES. Two arms on one line then count as two,
# which a `grep -c` never did either.
#
# THE MATCHERS TOLERATE WHITESPACE EVERYWHERE THE ENGINE DOES: `case`,
# `ToiletSearch`, `.`, the state name and the `:` may be separated by any
# amount of it, in any combination, once flattened. `q14_joindots` is kept
# because the terminal-statement extraction below still reads lines.
#
# TWO BOUNDS ON WHAT FLATTENING MAY BE READ AS SAYING, because the header of
# this file forbids a whole-file splice for a reason that still applies:
#
#   * IT IS NOT A CLAIM THAT TWO PHYSICAL LINES ARE ONE STATEMENT. QML/JS has
#     AUTOMATIC SEMICOLON INSERTION, and `return` followed by a newline is a
#     RESTRICTED PRODUCTION: ASI ends the statement there and whatever sits on
#     the next line is dead. Flattening is used to LOCATE LABELS and to COLLECT
#     the text of an arm, nothing more. The consequence is named rather than
#     hidden: a `return` with its value on the next line would be collected as
#     that arm's text even though the engine returns undefined, so the census
#     would report a sentence the arm cannot produce and the earned-claim
#     relation would fire on it. That is the fail-CLOSED direction -- a FAIL to
#     be looked at -- but the printed census would be wrong, and a reader who
#     hits it should fix the QML, not the census.
#   * IT IS APPLIED ONLY TO A CENSUS BODY, never to a whole file and never
#     where a line number is reported -- the same bound q14_joindots() records
#     for itself.
#
# AND ONE INHERITED BLIND SPOT: these bodies are read through strip_comments(),
# which tracks comments and NOT literals, so a `//` inside a string literal
# inside one of these blocks would truncate its line before flattening ever
# runs. None of the three blocks contains one today. MIT-QML-15(c) below has
# the literal-aware read for the one clause that measured a live exploit of it.
q14_flat()  { printf '%s\n' "$1" | sed 's/^[0-9]*:[ \t]\{0,1\}//' | tr '\n' ' '; }
q14_count() {   # $1 = flattened text, $2 = ERE. Counts OCCURRENCES, not lines.
  local n
  n="$(printf '%s' "$1" | grep -oE "$2" | grep -c . || true)"
  printf '%s' "$n"
}
# The case-label and default-label matchers, written once so the two census
# bodies cannot drift apart. $1 = state name.
q14_case_re()    { printf 'case[[:space:]]+ToiletSearch[[:space:]]*\\.[[:space:]]*%s[[:space:]]*:' "$1"; }
q14_default_re() { printf '(^|[^A-Za-z0-9_.])default[[:space:]]*:'; }

# ---- AC-14.36, THE HALF THAT READS WHAT AN ARM RETURNS -----------------
#
# Everything above and below this helper is a count or a position. NONE of it
# reads the STRING an arm produces, and AC-14.36's falsifier is written in
# those exact terms: "enumerate the State values reachable on each surface AND
# THE STRING EACH PRODUCES; LoadingCache on CoverPage produces 'No toilets
# found' today." Stage 5 measured the gap by restoring BUG-21 instance 1
# VERBATIM -- CoverPage's LoadingCache arm made to yield qsTr("No toilets
# found") again -- and this script's output was BYTE-IDENTICAL to baseline.
#
# q14_arms() splits a census body into `STATE<TAB>arm text`, one line per
# State value, so the clause below can ask what each arm SAYS rather than
# whether a label is present. Fall-through arms (`case A:` immediately
# followed by `case B:`) are assigned the SAME text, which is what the engine
# does; `default` is reported under the name `default`.
#
# It reads the body as a sequence of LABELS and the text between them, not as
# lines -- the body is flattened first, under the two bounds recorded above
# q14_flat().
q14_arms() {   # stdin: a census body (block_body | q14_joindots). stdout: STATE<TAB>text
  q14_flat "$(cat)" | awk '
    # A FALL-THROUGH LABEL MUST NOT END AN ARM. `case A: case B: return x`
    # gives BOTH A and B the text `return x`, which is what the engine does.
    # The text between two consecutive labels is whitespace, so the test is on
    # the TRIMMED buffer: whitespace-only means "still collecting labels",
    # never "this label produces nothing". Getting this wrong reports the four
    # deliberately-silent MapPage cells as producing NO value, which would
    # make the earned-claim relation below vacuous for three of them.
    function flush(   i, t) {
      t = buf; buf = ""
      gsub(/^[ \t]+/, "", t); gsub(/[ \t]+$/, "", t)
      if (t == "") return
      if (npend == 0) { print "ERR\ttext inside the switch belongs to no case label: " t; exit }
      for (i = 1; i <= npend; i++) printf "%s\t%s\n", pend[i], t
      npend = 0
    }
    {
      s = $0
      # Only the switch region: start after the first `switch (...)` and stop
      # when its brace closes. The terminal statement belongs to the MIT-QML-14(c)
      # clause below and must not be read as an arm.
      # Literal parentheses are written [(] and [)]: awk reads a backslashed
      # paren as a group opener and the match silently changes meaning.
      i = match(s, /switch[ \t]*[(][^)]*[)][ \t]*[{]/)
      if (i == 0) { print "ERR\tno switch found in this census body"; exit }
      s = substr(s, RSTART + RLENGTH)
      depth = 1
      out = ""
      n = length(s)
      for (k = 1; k <= n; k++) {
        ch = substr(s, k, 1)
        if (ch == "{") depth++
        else if (ch == "}") { depth--; if (depth == 0) break }
        out = out ch
      }
      if (depth != 0) { print "ERR\tthe switch in this census body never closed"; exit }
      # Walk the switch body label by label.
      while (match(out, /(case[ \t]+ToiletSearch[ \t]*\.[ \t]*[A-Za-z_][A-Za-z0-9_]*[ \t]*:|(^|[^A-Za-z0-9_.])default[ \t]*:)/) > 0) {
        buf = buf substr(out, 1, RSTART - 1)
        lab = substr(out, RSTART, RLENGTH)
        out = substr(out, RSTART + RLENGTH)
        flush()
        if (lab ~ /default/) name = "default"
        else { name = lab; sub(/^.*[.][ \t]*/, "", name); sub(/[ \t]*:$/, "", name) }
        pend[++npend] = name
      }
      buf = buf out
      flush()
    }'
}

# THE EARNED-CLAIM TABLE. AC-9.7's whole subject, in four rows.
#
# A SUBSTANTIVE CLAIM here is a statement of FACT ABOUT THE RESULT SET OR THE
# WORLD, and each is EARNED by exactly one State value -- the value that makes
# it true. Any other value producing it is asserting something the app has not
# established, which is BUG-21, BUG-16 and AC-9.7's failing state in one.
#
#   "No toilets found"  <- Empty       the server answered FOR THIS CENTRE AND
#                                      RADIUS. Only here is it a fact.
#   "Search failed"     <- Error       a query was made and it failed.
#   "Not searched yet"  <- NotSearched no query has been issued for this centre.
#   "No position"       <- NoPosition  positioning has SETTLED without a fix.
#
# "No position yet" IS DELIBERATELY NOT IN THIS TABLE, and the omission is
# stated rather than left to be noticed. On the cover it is produced by six
# arms, and in five of those it sits behind an explicit `!ToiletSearch.hasCentre`
# test -- so it is the GUARD'S OWN PREDICATE, not an unearned claim, and the
# sixth is AcquiringPosition, whose own sentence it is. A rule that forbade it
# outside AcquiringPosition would be forbidding the correct code.
#
# THIS TABLE IS A SECOND, INDEPENDENT READING OF THE SAME ARMS. The per-state
# EXPECTED-VALUE table lives in tests/tst_statecensus, which evaluates these
# bindings in a real QJSEngine, and a wrong edit there can be "fixed" by
# editing the expected value beside it. This relation cannot be fixed that
# way, because it never names a state's expected string -- it names which
# state OWNS a claim. Either instrument alone has a way to be satisfied
# wrongly; the pair does not.
q14_claim_table='No toilets found=Empty
Search failed=Error
Not searched yet=NotSearched
No position=NoPosition'

q14_check_claims() {
  # $1 = surface name (for the message)
  # $2 = STATE<TAB>text census
  # $3 = table, one `claim=owner` per line
  # $4 = match mode: `string` (the claim is a QML string literal and is matched
  #      WITH ITS QUOTES, so "No position" cannot match "No position yet") or
  #      `token` (the claim is an identifier and is matched on word boundaries)
  # $5 = the noun for the message ("substantive claim" / "placeholder kind")
  local surface="$1" census="$2" table="$3" mode="$4" noun="$5" claim owner st text re
  while IFS='=' read -r claim owner; do
    [ -z "$claim" ] && continue
    if [ "$mode" = "string" ]; then re="\"$claim\""
    else re="(^|[^A-Za-z0-9_])$claim([^A-Za-z0-9_]|\$)"; fi
    while IFS="$(printf '\t')" read -r st text; do
      [ -z "$st" ] && continue
      if printf '%s' "$text" | grep -qE -- "$re"; then
          if [ "$st" != "$owner" ]; then
            echo "FAIL: MIT-QML-14/AC-14.36/AC-9.7 -- on $surface the arm for ToiletSearch.$st can produce"
            echo "      the $noun '$claim', which is EARNED ONLY BY ToiletSearch.$owner."
            echo "      arm text: $text"
            echo "      AC-14.36's falsifier is written in exactly these terms: enumerate the State"
            echo "      values reachable on each surface AND THE STRING EACH PRODUCES. Pre-fix,"
            echo "      LoadingCache on CoverPage produced \"No toilets found\" -- BUG-21 instance 1 --"
            echo "      while the app was reading its own database. A count of case labels cannot see"
            echo "      that, and before cycle 7 stage 5 nothing in this tree could: restoring that one"
            echo "      arm VERBATIM left this script's output byte-identical to a green baseline. The"
            echo "      other instrument for the same property is tests/tst_statecensus, which EVALUATES"
            echo "      these bindings; if that suite is green and this is red, read the arm, not either."
            echo "      A surface that cannot ask a question must never answer one it has not earned."
            fail=1
          fi
      fi
    done <<CENSUS_EOF
$census
CENSUS_EOF
  done <<CLAIMS_EOF
$table
CLAIMS_EOF
}

# ONE CELL OF THE PRINTED CENSUS: every string literal (and, on MainPage,
# every kX placeholder constant) one arm can produce, in source order.
#
# THIS IS NOW SHARED WITH A CLAUSE THAT READS IT, AND THAT IS THE POINT.
# Until cycle 7 stage 6 this extraction existed only inside q14_census_line()
# and the comment there said, correctly, "DISPLAY ONLY -- no clause reads it".
# Stage 5 round 2 then measured the consequence: of four evasions that defeat
# this gate and are caught by tests/tst_statecensus, THREE MAKE THIS GATE
# PRINT THE MACHINE-READABLE SYMPTOM OF ITS OWN DEFEAT -- an empty cell, or
# the same state key twice -- AND NOTHING READ EITHER. A number makes a note
# auditable; it does not make it true, and a symptom nobody reads is a
# silence with a census printed over it.
#
# The extractor is factored out so the printed text and the asserted text are
# THE SAME TEXT BY CONSTRUCTION. A second copy would drift, and then the
# printed symptom and the checked property would be about different things --
# which is the failure this clause exists to end, re-committed in the repair.
q14_cell_of() {   # $1 = one arm's text. stdout: the cell, possibly empty.
  printf '%s' "$1" | grep -oE '"[^"]*"|k[A-Z][A-Za-z0-9_]*' | tr '\n' ' ' | sed 's/ *$//'
}

# The census as a PRINTABLE enumeration, one cell per arm. This is the "and
# the string each produces" half of AC-14.36's falsifier, printed on every run
# so a green result is a census and not a silence.
q14_census_line() {   # $1 = STATE<TAB>text census
  local st text
  while IFS="$(printf '\t')" read -r st text; do
    [ -z "$st" ] && continue
    printf '%s=[%s] ' "$st" "$(q14_cell_of "$text")"
  done <<CENSUS_EOF
$1
CENSUS_EOF
}

# ---- THE GATE READS ITS OWN PRINTED SYMPTOMS (cycle 7, stage 6) --------
#
# TWO PROPERTIES, ONE CLAUSE, and between them they close all three of the
# evasions stage 5 round 2 logged as "defeats the gate, caught only by
# tst_statecensus, and the gate prints the evidence":
#
#   (1) NO ARM'S CELL MAY BE EMPTY. Every arm of all three bindings returns a
#       sentence or a placeholder constant -- including the four deliberately
#       silent MapPage arms, whose cell is the literal `""` and is therefore
#       NOT empty. A cell that extracts to nothing means the arm produces its
#       value through something this gate cannot read: an identifier, a
#       property alias, a concatenation, a function call. THE CLAIM TABLE
#       ABOVE THEN CANNOT SEE IT -- q14_check_claims() greps the arm text for
#       the claim WITH ITS QUOTES, so `return root.emptyText` matches nothing
#       and passes in silence while the surface says whatever root.emptyText
#       says. That is BUG-21's exact shape wearing an indirection, and it
#       printed as `LoadingCache=[]` in a green run.
#
#   (2) THE KEYS MUST BE DISTINCT. q14_arms() emits one line per label, so a
#       switch carrying `case ToiletSearch.X:` twice emits X twice with two
#       different texts -- and in JavaScript THE FIRST ONE WINS while the
#       second is dead code that a reader (and a reviewer) will read as the
#       live one. The set comparison below cannot see this: q14_set_of() ends
#       in `sort -u`, which is CORRECT for a set equality and DESTROYS THE
#       DUPLICATE EVIDENCE in the same breath. Rather than weaken the set
#       check, the duplicate is read here, by a clause whose whole subject it
#       is -- extent and valence both stated: `sort -u` is right for "which
#       states are enumerated" and blind to "how many times", and those are
#       two different questions that were being answered by one pipeline.
#
# BOTH ARE FAIL-CLOSED. An arm this gate cannot read is a FAIL, never a skip
# (AC-12.5a(4)); a key it sees twice is a FAIL even though the switch still
# compiles and the suite may still be green, because "compiles" is not the
# property either instrument is attesting.
q14_check_cells() {   # $1 = surface name, $2 = STATE<TAB>text census
  local surface="$1" census="$2" st text cell dupes dup
  while IFS="$(printf '\t')" read -r st text; do
    [ -z "$st" ] && continue
    cell="$(q14_cell_of "$text")"
    if [ -z "$cell" ]; then
      echo "FAIL: MIT-QML-14/AC-14.36 -- on $surface the arm for ToiletSearch.$st has an EMPTY"
      echo "      census cell: it produces no string literal and no placeholder constant this"
      echo "      gate can read, so the earned-claim relation above passed over it in silence."
      echo "      arm text: ${text:-<empty>}"
      echo "      AC-14.36's falsifier is 'the State values reachable on each surface AND THE"
      echo "      STRING EACH PRODUCES'. An arm whose value comes from an identifier, an alias"
      echo "      or a call produces a string this gate cannot name -- and a claim it cannot"
      echo "      name is a claim it cannot forbid. Until cycle 7 stage 6 this printed as"
      echo "      '$st=[]' on a GREEN run and no clause read it. Return the sentence from the"
      echo "      arm, or extend this gate deliberately; do not leave the cell unreadable."
      echo "      The other instrument for this property is tests/tst_statecensus, which"
      echo "      EVALUATES the binding and will say what the arm actually renders."
      fail=1
    fi
  done <<CENSUS_EOF
$census
CENSUS_EOF
  # `sort | uniq -d`, NOT the `sort -u` the set check uses: the whole point is
  # to read what -u throws away.
  dupes="$(printf '%s\n' "$census" | cut -f1 | grep . | LC_ALL=C sort | uniq -d)"
  if [ -n "$dupes" ]; then
    for dup in $dupes; do
      echo "FAIL: MIT-QML-14/AC-14.36 -- on $surface the census key ToiletSearch.$dup appears MORE"
      echo "      THAN ONCE. A switch cannot reach a second label for the same value: in"
      echo "      JavaScript the FIRST arm wins and the later one is dead code that reads, to a"
      echo "      human and to a reviewer, like the live sentence."
      printf '%s\n' "$census" | awk -F'\t' -v s="$dup" '$1 == s { print "      arm: " $2 }'
      echo "      The set comparison below CANNOT see this -- q14_set_of() ends in 'sort -u',"
      echo "      which is correct for a set equality and destroys the duplicate evidence at the"
      echo "      same time. This clause reads what -u discards. Delete the dead arm, or make"
      echo "      the live one say what you meant."
      fail=1
    done
  fi
}

# (b) MapPage's `message` binding: ALL NINE values get their OWN arm --
#     including the deliberately-silent ones, written out because "fell off
#     the end" and "deliberately silent, and here is why" are different facts
#     and a default cannot distinguish them (AC-13.46(2)).
q14_mp_body="$(block_body "$q_mp" '^[[:space:]]*message:[[:space:]]*[{][[:space:]]*$' | q14_joindots)"
if [ -z "$q14_mp_body" ]; then
  echo "FAIL: MIT-QML-14(b) -- MapPage.qml has no 'message: {' value block, so the totality census"
  echo "      below would run over nothing. The locator has drifted or the binding was rewritten as"
  echo "      an expression; either way the census is the thing AC-14.36 asks for and it cannot be"
  echo "      taken. A census over an empty block proves nothing while printing green."
  fail=1
else
  q14_mp_flat="$(q14_flat "$q14_mp_body")"
  for _st in $q14_states; do
    _n="$(q14_count "$q14_mp_flat" "$(q14_case_re "$_st")")"
    if [ "$_n" != "1" ]; then
      echo "FAIL: MIT-QML-14(b)/AC-13.46(2) -- MapPage's 'message' binding gives"
      echo "      'case ToiletSearch.$_st:' $_n arm(s); exactly 1 required."
      echo "      EVERY ONE OF THE NINE State values has its OWN arm, INCLUDING the deliberately"
      echo "      silent ones (Querying, Ready, Empty, Error return \"\"). \"Fell off the end\" and"
      echo "      \"deliberately silent, and here is why\" are DIFFERENT FACTS and a default cannot"
      echo "      distinguish them -- which is BUG-16's whole shape: Idle, AcquiringPosition,"
      echo "      NoPosition and LoadingCache all painted the same bare, silent, ANSWER-SHAPED map."
      fail=1
    fi
  done
  _dn="$(q14_count "$q14_mp_flat" "$(q14_default_re)")"
  if [ "$_dn" != "0" ]; then
    echo "FAIL: MIT-QML-14(b) -- MapPage's 'message' binding carries $_dn 'default:' arm(s); 0 required."
    echo "      A default is what folds the silent cells back together with the unhandled ones."
    echo "      Counted on the FLATTENED statement, so 'default' on one line and ':' on the next --"
    echo "      one label to the engine, two lines to a grep -- fails here as it must. That exact"
    echo "      form restored this fall-through with the whole gate at exit 0 (MIT-QML-13(d2))."
    fail=1
  fi
  q14_mp_term="$(printf '%s\n' "$q14_mp_body" | q14_terminal)"
  if [ "$(q14_squash "$q14_mp_term")" != "$(q14_squash 'return ToiletSearch.lastErrorText')" ]; then
    echo "FAIL: MIT-QML-14(c) -- MapPage's 'message' binding must END, after the switch has closed,"
    echo "      in exactly 'return ToiletSearch.lastErrorText'."
    echo "      found: ${q14_mp_term:-<nothing after the switch>}"
    echo "      DELIBERATELY NOT \"\": when a tenth State value is added and this switch is not, the"
    echo "      map falls through to whatever the controller LAST SAID rather than to a bare,"
    echo "      answer-shaped screen that asserts \"there are no toilets here\" by implication."
    echo "      MainPage's kUnmapped principle in the form this surface can express: loud on the"
    echo "      device, never blank. The statement is located AFTER the switch closes on purpose -- a"
    echo "      return sitting inside the last case arm leaves a tenth value returning undefined."
    fail=1
  fi
fi

# (b)(c) CoverPage's placeholder `text` binding: EIGHT of the nine, with
#     Ready DELIBERATELY ABSENT. This label renders only when there is no
#     record, and Ready means ">= 1 candidate on screen", so Ready with
#     !haveRecord is a CONTRACT VIOLATION, not a state: it falls to the
#     terminal statement on purpose (ADR-033 §2). Asserted POSITIVELY as a
#     zero-count, so deleting the absence is as loud as deleting an arm.
q14_cp_body="$(block_body "$q_cp" '^[[:space:]]*text:[[:space:]]*[{][[:space:]]*$' | q14_joindots)"
if [ -z "$q14_cp_body" ]; then
  echo "FAIL: MIT-QML-14(b) -- CoverPage.qml has no 'text: {' value block for the AC-7.2 placeholder,"
  echo "      so the totality census below would run over nothing. BUG-21 lived in exactly this"
  echo "      binding; a census that cannot find it proves nothing while printing green."
  fail=1
else
  q14_cp_flat="$(q14_flat "$q14_cp_body")"
  for _st in $q14_states; do
    _n="$(q14_count "$q14_cp_flat" "$(q14_case_re "$_st")")"
    if [ "$_st" = "Ready" ]; then
      if [ "$_n" != "0" ]; then
        echo "FAIL: MIT-QML-14(b)/ADR-033 §2 -- CoverPage's placeholder names 'ToiletSearch.Ready'"
        echo "      $_n time(s); exactly 0 required. This label renders ONLY when there is no record,"
        echo "      and Ready means \">= 1 candidate on screen\" -- so Ready with !haveRecord is a"
        echo "      CONTRACT VIOLATION, not a state, and it must fall to the LOUD terminal statement"
        echo "      rather than be given a plausible sentence of its own. The absence is a DECISION"
        echo "      and is asserted positively so that deleting it is as loud as deleting an arm."
        echo "      Counted on the FLATTENED statement: 'case ToiletSearch.Ready' with the ':' on the"
        echo "      next line is one label to the engine, and a line-scoped count could not see it."
        fail=1
      fi
    elif [ "$_n" != "1" ]; then
      echo "FAIL: MIT-QML-14(b) -- CoverPage's placeholder gives 'case ToiletSearch.$_st:' $_n arm(s);"
      echo "      exactly 1 required. EIGHT of the nine State values get their own arm here; only"
      echo "      Ready is deliberately absent. This replaced an if-chain with no case for"
      echo "      LoadingCache and none for Querying, which is why BUG-21 had TWO live instances."
      fail=1
    fi
  done
  _dn="$(q14_count "$q14_cp_flat" "$(q14_default_re)")"
  if [ "$_dn" != "0" ]; then
    echo "FAIL: MIT-QML-14(b) -- CoverPage's placeholder carries $_dn 'default:' arm(s); 0 required."
    echo "      Ready's absence is the only fall-through, and it must reach the TERMINAL statement."
    echo "      Counted on the FLATTENED statement (see MapPage's sibling clause above)."
    fail=1
  fi
  q14_cp_term="$(printf '%s\n' "$q14_cp_body" | q14_terminal)"
  if [ "$(q14_squash "$q14_cp_term")" != "$(q14_squash 'return qsTr("Starting…")')" ]; then
    echo "FAIL: MIT-QML-14(c)/BUG-21 -- CoverPage's placeholder must END, after the switch has closed,"
    echo "      in exactly 'return qsTr(\"Starting…\")'."
    echo "      found: ${q14_cp_term:-<nothing after the switch>}"
    echo "      IT MUST NEVER END IN A SUBSTANTIVE CLAIM REACHED BY FALLING OFF THE END: THAT IS"
    echo "      BUG-21, AND THIS RULE EXISTS TO CATCH EXACTLY IT. The chain this replaced ended in"
    echo "      'return qsTr(\"No toilets found\")' -- a statement of fact about the world, reached by"
    echo "      fall-through -- and it was reached twice over: during a cache read (busy() is the"
    echo "      Overpass client's and is idle there) and, on the success path of EVERY FIRST SEARCH,"
    echo "      throughout the cross-thread parse and SQLite transaction, when the state is Querying"
    echo "      and busy() is already false. \"Starting…\" is an EXISTING catalogue string for this"
    echo "      surface, adds nothing to translate, and MAKES NO CLAIM ABOUT THE RESULT SET: visibly"
    echo "      wrong to a developer, harmless to a user -- the correct trade on a surface that"
    echo "      CANNOT ASK A QUESTION."
    fail=1
  fi
fi

# ---- AC-14.36: THREE SURFACES, THE STRING EACH ARM PRODUCES, AND THE ---
#      EARNED-CLAIM RELATION OVER ALL OF THEM
#
# WHY THIS BLOCK EXISTS AND THE TWO ABOVE ARE NOT ENOUGH. Everything above is
# a COUNT OF LABELS or a POSITION. AC-14.36 is about MEANING: "enumerate the
# State values reachable on each surface AND THE STRING EACH PRODUCES", and
# "ends in a default that is loud, NEVER IN A SUBSTANTIVE CLAIM". Stage 5
# measured the difference by restoring BUG-21 instance 1 VERBATIM -- one
# string in CoverPage's LoadingCache arm -- and this script's output was
# BYTE-IDENTICAL to a green baseline. Every label was still in place; only
# the sentence had changed, and nothing here read a sentence.
#
# AND THE CENSUS COVERS THREE SURFACES, NOT TWO. MainPage.qml's
# `placeholderKind` (MainPage.qml:68) is the THIRD consumer of
# SearchController::State and was in no clause of this gate: it is correct
# today and it was UNPINNED. Its shape is deliberately the OPPOSITE of the
# other two -- it ENDS IN A default, because the kUnmapped placeholder is
# drawn and loud, which is the same principle the other two express by
# refusing one -- so it is asserted as exactly one default arm returning
# kUnmapped rather than as zero defaults.
q14_mp_arms="$(printf '%s\n' "$q14_mp_body" | q14_arms)"
q14_cp_arms="$(printf '%s\n' "$q14_cp_body" | q14_arms)"
q14_mn_body="$(block_body "$q_mn" '^[[:space:]]*readonly[[:space:]]+property[[:space:]]+int[[:space:]]+placeholderKind:[[:space:]]*[{][[:space:]]*$' | q14_joindots)"
q14_mn_arms="$(printf '%s\n' "$q14_mn_body" | q14_arms)"

for _pair in "MapPage.qml/message:$q14_mp_arms" "CoverPage.qml/text:$q14_cp_arms" "MainPage.qml/placeholderKind:$q14_mn_arms"; do
  _sfc="${_pair%%:*}"; _cen="${_pair#*:}"
  if [ -z "$_cen" ] || printf '%s\n' "$_cen" | grep -q '^ERR'; then
    echo "FAIL: MIT-QML-14/AC-14.36 -- the arm census over $_sfc could not be taken:"
    echo "      ${_cen:-<the value block was not found>}"
    echo "      This is the clause that reads WHAT EACH ARM RETURNS. A census that cannot find its"
    echo "      switch proves nothing while printing green, which is the state stage 5 found the"
    echo "      whole of AC-14.36 in. AC-12.5a(4): unreadable is a FAIL, never a skip."
    fail=1
  fi
done

# The STATE SET each surface enumerates, derived from the arms and compared
# with what the header says exists. MapPage: all nine. CoverPage: eight, Ready
# absent by decision. MainPage: all nine plus `default`.
#
# `sort -u` IS CORRECT HERE AND BLIND BY DESIGN: the question is WHICH states
# are enumerated, and for that a set is the right object. It is NOT the answer
# to "how many times", and folding both questions into one pipeline is how a
# duplicate label survived every clause in this block. The multiplicity is
# read by q14_check_cells() above, which uses `sort | uniq -d` for exactly the
# evidence this `-u` discards. Two questions, two clauses, on purpose.
q14_set_of() { printf '%s\n' "$1" | cut -f1 | grep . | LC_ALL=C sort -u | tr '\n' ' ' | sed 's/ *$//'; }
q14_all9="$q14_states_sorted"
q14_cp_want="$(printf '%s\n' $q14_states | grep -v '^Ready$' | LC_ALL=C sort | tr '\n' ' ' | sed 's/ *$//')"
q14_mn_want="$(printf '%s\n' $q14_states default | LC_ALL=C sort | tr '\n' ' ' | sed 's/ *$//')"
q14_mp_set="$(q14_set_of "$q14_mp_arms")"
q14_cp_set="$(q14_set_of "$q14_cp_arms")"
q14_mn_set="$(q14_set_of "$q14_mn_arms")"
if [ "$q14_mp_set" != "$q14_all9" ]; then
  echo "FAIL: MIT-QML-14(b)/AC-14.36 -- MapPage's 'message' binding enumerates {$q14_mp_set};"
  echo "      the nine SearchController::State values are {$q14_all9}."
  fail=1
fi
if [ "$q14_cp_set" != "$q14_cp_want" ]; then
  echo "FAIL: MIT-QML-14(b)/AC-14.36 -- CoverPage's placeholder enumerates {$q14_cp_set};"
  echo "      it must enumerate {$q14_cp_want} -- the nine values with Ready ABSENT BY DECISION"
  echo "      (ADR-033 §2: Ready with no record is a contract violation, not a state)."
  fail=1
fi
if [ "$q14_mn_set" != "$q14_mn_want" ]; then
  echo "FAIL: MIT-QML-14(b)/AC-14.36 -- MainPage's 'placeholderKind' enumerates {$q14_mn_set};"
  echo "      it must enumerate {$q14_mn_want} -- all nine values AND a default. MainPage is the"
  echo "      THIRD State consumer and the one that ends loud by DRAWING kUnmapped rather than by"
  echo "      refusing a default; deleting its default would make a tenth value return undefined"
  echo "      and draw NOTHING, which is BUG-02's blank list exactly."
  fail=1
fi

# THE CELLS AND THE KEYS, on all three surfaces, BEFORE the relation below --
# because an empty cell is precisely what makes the relation below vacuous for
# that arm, and a duplicate key is what makes the set check above agree with a
# switch that has two answers for one state.
q14_check_cells "MapPage.qml (message)"           "$q14_mp_arms"
q14_check_cells "CoverPage.qml (placeholder)"     "$q14_cp_arms"
q14_check_cells "MainPage.qml (placeholderKind)"  "$q14_mn_arms"

# THE RELATION ITSELF, on all three surfaces.
q14_check_claims "MapPage.qml (message)"           "$q14_mp_arms" "$q14_claim_table" string "substantive claim"
q14_check_claims "CoverPage.qml (placeholder)"     "$q14_cp_arms" "$q14_claim_table" string "substantive claim"
# MainPage answers with a KIND, not a sentence, so its table is over the
# placeholder constants. kSearching is EXCLUDED because it has two legitimate
# owners (LoadingCache and Querying share one arm); kNone is excluded because
# it is returned ABOVE the switch, on `hasRows`, and belongs to no state; and
# kUnmapped is excluded because it is THE LOUD VALUE -- Ready with zero
# candidates routes to it ON PURPOSE (an invariant violation is not a state),
# so "produced by more than one arm" is its correct shape, not a defect.
q14_mn_claim_table='kEmptyRadius=Empty
kEmptyFilters=Ready
kNotSearched=NotSearched
kError=Error
kNoPosition=NoPosition
kAcquiring=AcquiringPosition
kStarting=Idle'
q14_check_claims "MainPage.qml (placeholderKind)"  "$q14_mn_arms" "$q14_mn_claim_table" token "placeholder kind"

# ---- AC-14.26: THE OBLIGATION IS VACUOUS, AND THE RECORD SAYS SO ------
#
# AC-13.46(2) requires BUG-16's four cells to sit on a PRINTED EXCEPTION LIST
# in tools/, with BUG-16 as their written reason, "deletion or a blank reason
# a FAIL". AC-14.26 then requires those four cells to LEAVE that list in the
# SAME change that gives them a statement -- "a cell that gains a string while
# staying on the exception list is a FAIL, and so is a cell that leaves the
# list without one."
#
# THERE IS NO SUCH LIST. It was specified at cycle 6 stage 1 and descoped with
# the instrument programme; it was never built. Confirmed independently at
# stage 4, at stage 5 and again here: `AC-13.46` occurs in tools/ exactly
# three times, all three inside the comment or FAIL text of OTHER clauses --
# once in the AC-13.48 participle-rule residual above, twice in MIT-QML-14(b)
# below -- and neither of the two occurrences of the phrase "exception list"
# in tools/ is this list. So AC-14.26's antecedent does not exist: the four
# cells cannot leave a list that was never written, and the criterion can be
# neither discharged nor violated as worded.
#
# THIS IS RECORDED RATHER THAN SATISFIED BY INVENTING THE LIST. Writing a list
# in cycle 7 purely so that the same change can delete it would manufacture
# evidence for a criterion instead of meeting it, which is the M-3 class
# AC-14.24 was opened for. The HONEST discharge is the PROPERTY the criterion
# is about -- every one of BUG-16's four cells has a statement of its own --
# and that is asserted here, positively, over the arms the census above read.
# REQUIREMENTS.md and STATE.md are not this script's to edit; the correction
# is owed to them and is stage 1's to make. A second, separate citation is
# wrong in the same direction and is flagged with it: AC-14.2a cites
# "AC-13.46's existing gate pin on the NotSearched arm" as the thing this
# cycle EXTENDS. No clause in tools/ belongs to AC-13.46. The NotSearched arm
# is covered by MIT-QML-14's census, which CYCLE 7 ITSELF BUILT -- so there
# was nothing EXISTING to extend, and a criterion that rests on an inherited
# pin rests on nothing.
for _cell in Idle AcquiringPosition NoPosition LoadingCache; do
  _txt="$(printf '%s\n' "$q14_mp_arms" | awk -F'\t' -v s="$_cell" '$1 == s { print $2 }')"
  _lit="$(printf '%s' "$_txt" | grep -oE 'qsTr[[:space:]]*\([[:space:]]*"[^"]+"' | head -1)"
  if [ -z "$_lit" ]; then
    echo "FAIL: AC-14.26/AC-13.46(2)/BUG-16 -- MapPage's arm for ToiletSearch.$_cell produces no"
    echo "      non-empty qsTr() statement. found: ${_txt:-<no arm>}"
    echo "      These are BUG-16's four cells: before this cycle Idle, AcquiringPosition,"
    echo "      NoPosition and LoadingCache all painted the same bare, silent, ANSWER-SHAPED map --"
    echo "      a screen that asserts \"there are no toilets here\" by implication while the app has"
    echo "      not looked. AC-14.26 says each gains a statement; this is that assertion. Losing one"
    echo "      re-commits BUG-16 on the surface the cycle exists to make honest."
    fail=1
  fi
done

# MainPage's default arm must BE the loud one.
q14_mn_def="$(printf '%s\n' "$q14_mn_arms" | awk -F'\t' '$1 == "default" { print $2 }')"
if ! printf '%s' "$q14_mn_def" | grep -qE '(^|[^A-Za-z0-9_])kUnmapped([^A-Za-z0-9_]|$)'; then
  echo "FAIL: MIT-QML-14(c)/AC-14.36 -- MainPage's 'placeholderKind' default arm must return kUnmapped."
  echo "      found: ${q14_mn_def:-<no default arm>}"
  echo "      kUnmapped is the DRAWN placeholder -- loud on the device, never a blank screen. A"
  echo "      default returning any of the eight specific kinds would give a tenth State value a"
  echo "      plausible sentence it has not earned, which is the same defect as CoverPage's"
  echo "      pre-fix fall-through to \"No toilets found\" wearing a different surface's clothes."
  fail=1
fi

# ---- MIT-QML-15(4)(5): NON-REGRESSION ON THE SIBLING SURFACES ---------
#
# Nine counts (eight until the C10 rename split SettingsPage's single
# actionText zero-count into two: one per meaning), each naming the state it
# forbids. AC-14.5a's antecedent is
# "saved rows are on screen", so the surfaces that render no result set must
# not acquire the qualifier, and the surfaces that do must carry exactly one
# renderer of it -- half B has one caller on the map exactly as maxHeight does.
#
# THE ANCHOR WAS THE DEFECT. These counts were `^[[:space:]]*savedText:` --
# LINE-START, so `width: 1; savedText: "x"` on one line, or `savedText` with
# its `:` on the next, counted ZERO. The two ZERO-counts are the fail-open
# half: SettingsPage could acquire the qualifier, and DetailPage the
# subMessage, with this block green. They are now counted as BINDING TARGETS
# anywhere in the flattened file, as OCCURRENCES rather than as matching
# lines, with a token boundary in front so a READ of `notes.savedText` or
# `root.savedText` is not mistaken for a binding of it.
# RESIDUAL, stated: a BARE `savedText` sitting immediately before the `:` of
# a ternary would over-count. That direction is fail-CLOSED (the count rises
# and the clause FAILS), and no such form exists in these five files today.
q15_bind_n() {   # $1 = file, $2 = ERE for the binding target, colon excluded
  local n
  n="$(strip_comments "$1" | tr '\n' ' ' \
       | grep -oE "(^|[^A-Za-z0-9_.])$2[[:space:]]*:" | grep -c . || true)"
  printf '%s' "$n"
}
c4_expect "$(q15_bind_n "$q_st" 'savedText')" 0 \
  "MIT-QML-15(4) -- SettingsPage.qml must set savedText exactly 0 times: AC-14.5a's antecedent is 'saved ROWS are on screen' and that page renders no result set at all, so the qualifier there would be a claim about rows the surface does not have (AC-9.7)"
c4_expect "$(q15_bind_n "$q_mp" 'savedText')" 1 \
  "MIT-QML-15(4)/AC-14.5a -- MapPage.qml must bind SearchOutcomeNote.savedText exactly once: half B has ONE renderer on the map (as maxHeight has one caller), so a second binding is a second decider and a zeroth is the DELETION of the saved half the split was written to prevent"
# THE SLOT IS `outcomeText` AND NOT `actionText` (C10, cycle 11). The name it
# carried when ADR-057 landed was ALREADY TAKEN one component away, for an
# incompatible meaning: StatusBanner.qml declares `property string actionText`
# as the CAPTION OF ITS BUTTON (MainPage binds it to "Open map", "Search now",
# "Retry", "Clear filters") and Silica's EmptyState uses it the same way --
# which is why MIT-QML-06 above lumps text|hintText|actionText. This slot is
# not a caption and NAMES NO CONTROL (OQ-81 is open). The rename is therefore
# the fix, not a preference, and the two counts below are asymmetric ON
# PURPOSE: the OLD name keeps its SettingsPage zero-count as well as the new
# one, because BOTH statements are true of that page and each forbids a
# different thing -- `outcomeText` there would be a sentence about a tap that
# surface cannot receive, and `actionText` there would be a banner/EmptyState
# action that surface does not have. A rule that is still true is not deleted
# merely because it is no longer the rule that changed.
c4_expect "$(q15_bind_n "$q_mp" 'outcomeText')" 1 \
  "MIT-QML-15(4)/ADR-057 -- MapPage.qml must bind SearchOutcomeNote.outcomeText exactly once: the decline statement has ONE renderer on the map, so a SECOND binding is a SECOND DECIDER of what a declined tap says (and the two would diverge) and a ZEROTH is the DELETION of the decline sentence -- BUG-29(a) restored with the enum published, the string translated and no symptom anywhere else in the tree"
c4_expect "$(q15_bind_n "$q_st" 'outcomeText')" 0 \
  "MIT-QML-15(5)/ADR-057 -- SettingsPage.qml must set outcomeText exactly 0 times: that page renders NO search action, so a sentence about 'your last tap' there would be a claim about a tap that surface cannot receive -- AC-9.7's earned-claim rule applied to the action instead of to the rows"
c4_expect "$(q15_bind_n "$q_st" 'actionText')" 0 \
  "MIT-QML-15(5)/C10 -- SettingsPage.qml must set actionText exactly 0 times: it renders no StatusBanner and no EmptyState, so it has no action to caption. KEPT AFTER THE outcomeText RENAME because it is still true and still means something -- it forbids the BUTTON-CAPTION sense, which is the sense that name now has everywhere in this tree"
c4_expect "$(q15_bind_n "$q_dp" 'subMessage')" 0 \
  "MIT-QML-15(4) -- DetailPage.qml, the other StatusBanner caller, must set subMessage exactly 0 times: it renders one record, not a result set"
c4_expect "$(q15_bind_n "$q_mn" 'subMessage')" 1 \
  "MIT-QML-15(4) -- MainPage.qml must bind StatusBanner.subMessage exactly once (ADR-032 §4: the qualifier on the error showing, reusing notes.savedText so the catalogue gains nothing)"
c4_expect "$(q15_bind_n "$q_sb" 'property[[:space:]]+string[[:space:]]+subMessage')" 1 \
  "MIT-QML-15(4) -- StatusBanner.qml must declare 'property string subMessage' exactly once"
q15_sb_lbl="$(c4_count_re "$q_sb" 'Label[[:space:]]*\{')"
q15_sb_tf="$(c4_count_fx "$q_sb" 'textFormat: Text.PlainText')"
if [ "${q15_sb_lbl:-x}" != "${q15_sb_tf:-y}" ]; then
  echo "FAIL: MIT-QML-01/MIT-QML-15(5) -- StatusBanner.qml has $q15_sb_lbl 'Label {' block(s) and"
  echo "      $q15_sb_tf 'textFormat: Text.PlainText' line(s); they must be EQUAL."
  echo "      Written as an EQUALITY rather than as a fixed number because this file had no such"
  echo "      clause at all until the qualifier Label arrived, and a fixed number would have to be"
  echo "      edited for every legitimate Label -- which is how a count stops being read. Every"
  echo "      Label rendering a caller's string sets textFormat explicitly, whatever the caller"
  echo "      hands it (MIT-QML-01); the banner's strings are already localised and free of raw"
  echo "      status codes, and it is rendered through an explicit PlainText all the same."
  fail=1
fi

# WHAT THIS BLOCK MEASURED, PRINTED ON EVERY RUN so a green result is a
# number rather than a silence -- and so the AC-14.36 census has a machine
# half that cannot go stale against the header.
echo "note: MIT-QML-14 census: SearchController::State = {$q14_states_sorted}"
echo "note: MIT-QML-14 census: MapPage.message gives all $(printf '%s\n' "$q14_states" | grep -c .) value(s) an own arm and ends in"
echo "      '${q14_mp_term:-?}'; CoverPage's placeholder gives 8 an own arm, names Ready ZERO times"
echo "      (contract violation, falls through on purpose) and ends in '${q14_cp_term:-?}'."
echo "note: AC-14.36 census -- THE VALUE EACH ARM CAN PRODUCE, on all THREE State consumers."
echo "      MapPage.qml/message:          $(q14_census_line "$q14_mp_arms")"
echo "      CoverPage.qml/placeholder:    $(q14_census_line "$q14_cp_arms")"
echo "      MainPage.qml/placeholderKind: $(q14_census_line "$q14_mn_arms")"
echo "      Earned-claim relation held on all three: \"No toilets found\" only under Empty,"
echo "      \"Search failed\" only under Error, \"Not searched yet\" only under NotSearched,"
echo "      \"No position\" only under NoPosition; the MainPage kinds likewise. \"No position yet\""
echo "      is deliberately NOT in that table -- it is the \`!hasCentre\` guard's own predicate."
echo "note: AC-14.26 IS NOT DISCHARGED BY THIS BLOCK AND CANNOT BE, AS WORDED. It requires"
echo "      BUG-16's four cells to LEAVE AC-13.46(2)'s printed exception list. THAT LIST DOES NOT"
echo "      EXIST in tools/ -- specified at cycle 6 stage 1, descoped with the instrument"
echo "      programme, never built -- so the obligation is VACUOUS, not met. What IS asserted"
echo "      above is the property the criterion is about: each of Idle, AcquiringPosition,"
echo "      NoPosition and LoadingCache has a non-empty statement of its own on MapPage. The"
echo "      wording correction is owed to REQUIREMENTS.md and is stage 1's, not this script's;"
echo "      AC-14.2a's citation of \"AC-13.46's existing gate pin on the NotSearched arm\" is wrong"
echo "      the same way -- there was no such pin, and this census is the first cover of that arm."
echo "note: MIT-QML-15: note slots in source order ${son_text_order:-?}; AttributionLabel is the"
echo "      last-declared element in MapPage.qml and carries the maximum explicit z (${q15_attz:-?} of"
echo "      {$(printf '%s' "$q15_zs" | LC_ALL=C sort -n | tr '\n' ' ')})."
echo "note: MIT-QML-14/-15 RESIDUAL: every clause above is a SOURCE-FORM relation. None of them"
echo "      shows one glyph painted, shows the note VISIBLE in any state, shows the ODbL badge"
echo "      legible, or evaluates a single binding. MIT-QML-15(1) prefers a real-QQmlEngine case"
echo "      for the three-term disjunction and it is NOT AVAILABLE off-device (SearchOutcomeNote"
echo "      imports Sailfish.Silica 1.0), so the positive-count form above is the fallback that row"
echo "      names. B-6 IS NOT DISCHARGED BY ANY OF IT: the ODbL photograph with the badge TAPPED is"
echo "      still owed, and so is AC-13.3a's rendering evidence."

fi  # end: all MIT-QML-14/-15 subject files present

# MIT-POL-15(c) -- THE HONESTY CONDITION, and it is binding.
# US-15 makes a covered "Search here" tap issue nothing and say nothing, and
# AC-13.5a binds noMarkersLabel to the EARNED Empty state -- which is exactly
# the state a covered tap leaves the user in. So the map would advise the
# control it has just stopped honouring, at the very centre the advice is
# shown for: AC-9.7's forbidden claim and T-Q14's class, created by this cycle
# on the surface this cycle exists to make honest. NG-56 permits no new
# wording here (AC-13.45 is its single exception), so the advice is DROPPED,
# not reworded.
echo "== MIT-POL-15(c) / US-15 no surface advises a declined control =="
if [ -f "$mp4" ]; then
  nm_text="$(strip_comments "$mp4" | awk '
    /^[[:space:]]*id:[[:space:]]*noMarkersLabel[[:space:]]*$/ { seen = 1 }
    seen && /^[[:space:]]*text:/ { print; exit }')"
  if [ -z "$nm_text" ]; then
    echo "FAIL: MIT-POL-15(c) -- MapPage.qml has no noMarkersLabel text: line to check"
    fail=1
  elif printf '%s\n' "$nm_text" | grep -qF 'Search here'; then
    echo "FAIL: MIT-POL-15(c) -- the noMarkersLabel text names 'Search here' while US-15 ships. A tap"
    echo "      declined by coverage or by the answered-key window issues nothing, so this label would"
    echo "      advise a no-op at the centre it is shown for (AC-9.7's forbidden claim, T-Q14's class)."
    echo "      found: $nm_text"
    fail=1
  fi
  # AC-13.5a -- and it is bound to the EARNED condition, not to an empty model.
  nm_vis="$(strip_comments "$mp4" | awk '
    /^[[:space:]]*id:[[:space:]]*noMarkersLabel[[:space:]]*$/ { seen = 1 }
    seen && /^[[:space:]]*visible:/ { d = 1 }
    d { print; if (/&&|\|\||\)[[:space:]]*$/ || /^[[:space:]]*visible:.*[^&|][[:space:]]*$/) n++ }
    d && n > 6 { exit }')"
  if ! printf '%s\n' "$nm_vis" | grep -q 'ToiletSearch.Empty'; then
    echo "FAIL: AC-13.5a -- noMarkersLabel.visible must name the EARNED ToiletSearch.Empty state. Bound"
    echo "      to an empty MODEL alone it asserts 'there are no toilets here' after a search that"
    echo "      FAILED -- AC-9.7's forbidden claim, on the surface BUG-11 exists to fix."
    fail=1
  fi
fi

# ======================================================================
# FR-32 / FR-33 / AC-13.8a / AC-13.9a / AC-13.42 -- SEARCH-OUTCOME COVERAGE
# (cycle 6; OQ-23 answered in ARCHITECTURE §19.3, ADR-022, ADR-023)
# ======================================================================
#
# WHY THIS EXISTS, and it is the whole lesson of BUG-11. AC-9.8 -- the only
# criterion with a test behind it -- reads "exactly one rendered MainPage
# state. A test enumerates the enum." The test enumerates the ENUM; nothing
# enumerated the SURFACES. The property is states x surfaces and the gate
# measured one dimension. Four passes over MapPage.qml then answered "does
# this page report failures?" with YES -- because it reports the failure of
# the thing it DRAWS (tiles) and was silent about the failure of the thing it
# is FOR.
#
# So both sets are DERIVED FROM THE TREE and compared, and the initiator
# predicate in particular is a COMPUTED CLOSURE rather than a name list: a
# four-name grep is the same one-dimensional measurement, and it cannot see
# SettingsPage, whose initiation is a SETTINGS WRITE with a connected query
# slot. No artifact in this project had ever mentioned that surface.
echo "== FR-32 / ADR-022 search-outcome coverage =="

# (5) EXCEPTIONS, file|what|reason. An entry with an empty reason is itself a
#     FAIL. EMPTY ON THE FR-32 SIDE, and that is stronger than a justified
#     entry: SettingsPage was given a SURFACE, not an exception, because
#     AC-13.1a says reporting on another page IS the defect.
fr32_exceptions="$(cat <<'FR32EXC'
FR32EXC
)"

# The FR-33 side carries exactly one, and it is a different QUANTITY rather
# than a waiver: elapsed time, not remaining time.
fr33_exceptions="$(cat <<'FR33EXC'
qml/pages/MainPage.qml|UnitFormatter.age(ToiletSearch.dataFetchedAtUtc, ClockService.nowUtc)|elapsed, not remaining -- AC-13.9a's named exception (UnitFormatter::age); it combines a FETCH TIME with a clock, not a DEADLINE with a clock
FR33EXC
)"

fr32_py="$(cat <<'FR32PY'
import os, re, sys

root    = sys.argv[1]
edge_in = sys.argv[2]
exc32   = sys.argv[3]
exc33   = sys.argv[4]

qml_dir   = os.path.join(root, "qml")
src_dir   = os.path.join(root, "src")
sc_h      = os.path.join(root, "src", "search", "SearchController.h")
sc_c      = os.path.join(root, "src", "search", "SearchController.cpp")
allowlist = os.path.join(root, "tests", "qmlsurface", "QmlSurfaceAllowlist.h")
note_qml  = os.path.join(root, "qml", "components", "SearchOutcomeNote.qml")
# MIT-QML-13(b1): a member of THIS block's invariance corpus and of nothing
# else here -- no rule scans it.
fixture_qml = os.path.join(root, "tools", "fixtures", "strip_comments.fixture")
# MIT-QML-13(b1)(b2), cycle 9: the ECMAScript-literal half of this scanner's
# shape list. A SECOND file because strip_comments.fixture is one half of a
# BYTE-FOR-BYTE pinned pair for the SHELL scanner, which implements none of
# these states; putting the cases there would move pinned bytes without
# changing anything the shell scanner does. Read by the python (b1) loops and
# -- since the cycle-9 re-review's M4 -- by the (b2) OUTPUT ORACLE in the
# FR-27 block, which pins both stripper outputs AND the census counts against
# strip_js.fixture.expected. No RULE scans it.
fixture_js = os.path.join(root, "tools", "fixtures", "strip_js.fixture")
# THE SECOND ECMAScript FIXTURE, and the reason there are two is mechanical:
# a "runs to END OF FILE" case ENDS ITS FILE. strip_js.fixture ends with an
# unterminated TEMPLATE literal, which consumes everything after it, so the
# unterminated STRING case cannot also live there -- whichever came second
# would sit inside the first and never be reached. Two to-EOF states, two
# files, both in every corpus and both pinned.
fixture_js_eof = os.path.join(root, "tools", "fixtures", "strip_js_eof.fixture")

findings = []
def fail(msg): findings.append(msg)
def rel(p):    return os.path.relpath(p, root)
def emit_and_exit():
    for m in findings: print("FAIL: " + m)
    sys.exit(1 if findings else 0)

def read(p):
    try:
        with open(p, "r", errors="replace") as fh: return fh.read()
    except Exception as e:
        fail("FR-32: cannot read %s (%s)" % (rel(p), e)); return ""

# MIT-QML-13(b1)(b2): the states and transitions blank_comments() implements,
# declared beside it so the census cannot fall behind the loop in EITHER
# direction -- a name the loop bumps that is not here FAILS, and a name here
# the corpus never exercises FAILS. blank_strings() implements a strict SUBSET
# of these states, so one census covers both.
PY_SHAPES = ("STATE-OUTSIDE", "STATE-STRING-DOUBLE", "STATE-STRING-SINGLE",
             "STATE-LINE-COMMENT", "STATE-BLOCK-COMMENT",
             "EDGE-STRING-ESCAPE", "EDGE-STRING-CLOSED",
             "EDGE-STRING-SPANS-LINES", "EDGE-STRING-UNTERMINATED-AT-EOF",
             "EDGE-COMMENT-EXOTIC-TERMINATOR",
             "EDGE-COMMENT-MARKER-INSIDE-STRING",
             "EDGE-BLOCK-SPANS-LINES", "EDGE-BLOCK-UNTERMINATED",
             "STATE-REGEX-LITERAL", "STATE-TEMPLATE-LITERAL",
             "EDGE-REGEX-CHAR-CLASS", "EDGE-REGEX-NEWLINE-ABORTED",
             # cycle-9 RE-REVIEW, H1. The regex-vs-division decision is now
             # a set of NAMED BRANCHES and each of them is a transition, so
             # each is counted and each must have a fixture case. The two
             # DIVISION names are here for the same reason the REGEX ones
             # are: H1 was open in BOTH directions, and a census that only
             # watches the reading it got wrong last time is the same
             # enumerated-list defect one cycle later.
             "EDGE-REGEX-AFTER-CONTROL-PAREN",
             "EDGE-DIVISION-AFTER-CALL-PAREN",
             "EDGE-DIVISION-AFTER-INCREMENT",
             "EDGE-TEMPLATE-INTERPOLATION",
             "EDGE-TEMPLATE-UNTERMINATED")

# ---- ECMAScript LITERAL FORMS THAT ARE NEITHER CODE NOR COMMENT ---------
#
# MIT-QML-13(b1), cycle 9, T-Q32/T-Q33 class. Two literal forms below are
# copied VERBATIM rather than blanked, and the direction is deliberate: every
# caller of these two functions is a PROHIBITION rule, so leaving text visible
# errs CLOSED (a token that is really there is still read) while blanking it
# errs OPEN. A '/' that is really a division and is misread as a regex
# therefore costs a few characters that are not blanked; the converse mistake
# -- the one this script shipped until cycle 9 -- hid whole lines:
#   `s.replace(/[//]/g, "") ; root.preventStealing = true`
# read the '//' inside the character class as a line comment and blanked the
# assignment after it. The same defect ran in the DERIVATION direction as
# well, one character wide: a regex holding a quote (`/"/g`) opened string
# state and swallowed the rest of the line of a SYSROOT file, which can move a
# handler in or out of limb (vi)'s reacting set.
RX_KW = frozenset(("return", "typeof", "instanceof", "in", "new",
                   "delete", "void", "throw", "case", "do", "else",
                   "yield", "await"))

# `of` IS NOT IN THAT SET, and its absence is deliberate. Every other word
# above is a RESERVED word and cannot be an identifier; `of` is CONTEXTUAL,
# so `var of = 4; var q = of / 2, s = "a/b"` is legal code in which the '/'
# is a DIVISION -- and reading it as a regex swallowed the quote and blanked
# the rest of the line (cycle-9 adversarial pass). The only place `of` is an
# operator is a for-of head, where the regex position is after the ')' and is
# decided by the paren rule below.

# THE WORDS THAT MAKE A `( ... )` GROUP A CONTROL-FLOW HEAD rather than a
# call or a parenthesised expression. This set is the whole content of the
# cycle-9 RE-REVIEW's H1: the previous form returned "division" for EVERY
# ')', and `if (t) /[//]/.test(t)` is a REGEX, so scan_regex was never
# called, the '//' inside the character class was read as a line comment,
# and `root.preventStealing = true` after it was blanked -- limb (vi)
# counted 0 on a REAL SHIPPED FILE and the gate exited 0. ECMAScript settles
# this by looking at what the MATCHING '(' belongs to, which is what the
# paren stack below carries.
RX_PAREN_KW = frozenset(("if", "for", "while", "with", "switch", "catch"))

# THE FOUR ECMAScript LINE TERMINATORS. A '//' comment ends at EVERY one of
# them and a regex literal may cross NONE of them. A scanner that knows only
# LF blanks code the engine EXECUTES: `var a = 1 // c<U+2028>root.preventStealing
# = true` runs the assignment, and both scanners in this project hid it until
# the cycle-9 adversarial pass. Verified against the engine, not assumed --
# qmllint ends the comment at CR, LS and PS and parses what follows as code.
LINE_TERM = "\n\r\u2028\u2029"   # LF, CR, LINE SEPARATOR, PARAGRAPH SEPARATOR
# THE \r LIMB IS UNREACHABLE HERE AND IS KEPT AS A GUARD, NOT AS A CLAIM.
# Cycle-9 re-review #2, a Low, and it is worth the four lines because the
# sentence it corrects -- "all four ECMAScript line terminators" -- is the
# kind that stops a reader checking. read() opens in TEXT MODE, so python
# universal-newline translation has already turned every CR and CRLF into a
# LF before this set is consulted; no character in `src` is ever "\r". The
# BEHAVIOUR is nonetheless correct, and correct for that same reason rather
# than by accident of this set: the translation maps a CR onto the LF this
# scanner does handle, so a comment the engine ends at a CR is ended here
# too. The limb stays so that opening in binary or with newline="" cannot
# silently make the file WRONG, and this note stays so that nobody reads it
# as evidence that the CR path is exercised -- it is not, by any corpus.
# The sibling awk scanner in tools/check-security-gates.sh reads RECORDS at
# "\n" and therefore DOES see a CR inside $0; its limb is live. The two
# claims are different and must not be quoted as one.
WS = " \t" + LINE_TERM

# The marker left in prev_ch by a COMPLETED VALUE -- a string, a regex or a
# template literal. It is deliberately NOT ')': ')' now consults the paren
# stack, and a value is not a parenthesis. `"a" / 2` is a division and
# `f(a) / 2` is a division, but they are division for DIFFERENT REASONS and
# spelling them the same character is how the stack would be read stale.
VALUE_END = "\x00"


# ---- THE RESIDUAL OF THIS SCANNER, MEASURED AND NAMED --------------------
#
# Stated here rather than left to be discovered, because an unmeasured premise
# about a stripper is what cost this project H1, then H2, then three more
# fail-opens in an adversarial pass.
#
# (r1) THE '}' BRANCH IS A CONVENTION, NOT A DERIVATION. Distinguishing a
#      block-closing '}' from an object-literal-closing one needs a parser.
#      The convention (block, so a regex may start) is what every ECMAScript
#      lexer uses. The shape it gets wrong is `var o = {a:1} / 2, s = "x/y"`
#      -- arithmetic on an object literal, which is not valid arithmetic --
#      and there the misread regex swallows one quote. Zero instances in any
#      corpus this gate reads.
#
# (r2) WHAT USED TO STAND HERE WAS FALSE AND IS STRUCK. It read: "a string
#      literal that does not close on its line is terminated at the newline,
#      so the lines after it are read as CODE ... THE DIRECTION IS CLOSED --
#      shader text is read as code, so a rule can only ever match MORE, never
#      less." IT IS FAIL-OPEN. QML accepts a multi-line string literal; when
#      the body a newline-terminated reading re-exposes as "code" contains an
#      unterminated `/*`, comment state opens on text that is really string
#      content and the comment then swallows the REAL code after the literal
#      closes -- straight through a prohibited token, on a file qmllint
#      accepts. Both gates exited 0 on an injected `new XMLHttpRequest()`.
#      The reading is now the engine's: a string literal MAY span lines, and
#      a quote that closes NOWHERE in the file is not a literal at all (that
#      is a typo, and letting it run to end of file would blind everything
#      after it). Both directions are counted -- EDGE-STRING-SPANS-LINES and
#      EDGE-STRING-UNTERMINATED-AT-EOF -- so neither is a premise again.


def rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
    """True when a '/' here OPENS a regex literal rather than being the
    division operator. Decided from the last significant token, which is the
    only thing that distinguishes them in ECMAScript.

    EVERY BRANCH IS NAMED, because both error directions are fail-OPEN and
    the cycle-9 re-review demonstrated both:
      - a regex misread as a division lets the '//' inside `/[//]/` open
        line-comment state and blanks the rest of the line (H1, direction A);
      - a division misread as a regex swallows an odd number of quotes,
        inverts string parity, and blank_strings then blanks the rest of the
        line (H1, direction B). "Literals are copied verbatim, so a misread
        division leaves text visible" was the claim this refutes: the text of
        the LITERAL is visible, the text AFTER it is not.
    """
    if prev_ch is None:
        return True                       # start of file: a value may start
    if prev_ch == VALUE_END:
        return False                      # `"a" / 2`, `/re/ / 2`
    if prev_ch == ')':
        # `if (t) /re/` REGEX; `f(a) / 2` DIVISION. paren_word is the word
        # that was in front of the '(' this ')' closed. When there is NO such
        # record -- the stack underflowed -- the answer is UNKNOWN, and an
        # unknown must not license blanking: read it as a regex, which is
        # copied verbatim and hides nothing.
        return paren_word is None or paren_word in RX_PAREN_KW
    if prev_ch == ']':
        return False                      # `a[0] / 2`, `[1,2] / 2`
    if prev_ch == '}':
        # A '}' ends a BLOCK far more often than an object literal, and a
        # statement may begin with a regex. This is the one branch that is a
        # convention rather than a derivation; see (r1) above.
        return True
    if prev_ch in "+-" and doubled:
        return False                      # `i++ / 2`, `i-- / 2`
    if prev_ch.isalnum() or prev_ch in "_$":
        # A WORD REACHED THROUGH '.' IS A PROPERTY NAME, NEVER AN OPERATOR.
        # `o.in / 2`, `o.return / 2`, `o.new / 2` are divisions on a member;
        # without this clause the keyword set claimed them and blank_strings
        # blanked the rest of the line (cycle-9 adversarial pass).
        return (not after_dot) and prev_word in RX_KW
    return True                           # after an operator or a separator


def scan_regex(src, i):
    """src[i] is '/'. -> (index past the literal AND its flags, whether a '/'
    appeared inside a [...] class), or (None, False) when it does not close on
    its own line. A regex literal cannot cross a LINE TERMINATOR -- any of the
    four -- so the terminator is the ABORT condition and the '/' is re-read as
    an ordinary character: a misread division can never run away to end of
    file."""
    j, n = i + 1, len(src)
    cls = cls_slash = False
    while j < n:
        ch = src[j]
        if ch in LINE_TERM:
            return (None, False)
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if cls:
            if ch == '/':
                cls_slash = True
            elif ch == ']':
                cls = False
            j += 1
            continue
        if ch == '[':
            cls = True
            j += 1
            continue
        if ch == '/':
            j += 1
            while j < n and src[j].isalpha():
                j += 1
            return (j, cls_slash)
        j += 1
    return (None, False)


def scan_string(src, i):
    """src[i] opens a string literal. -> the index PAST the closing quote, or
    None when that quote closes NOWHERE in the file.

    IT MAY CROSS LINE TERMINATORS, because QML's engine accepts that and
    Silica's own GLSL `vertexShader: "..."` blocks are written that way. See
    (r2) above for what the newline-terminated reading cost."""
    q = src[i]
    n = len(src)
    j = i + 1
    while j < n:
        if src[j] == '\\' and j + 1 < n:
            j += 2
            continue
        if src[j] == q:
            return j + 1
        j += 1
    return None


def scan_template(src, i, b=None):
    """src[i] is '`'. -> the index PAST the closing backtick, or len(src)
    when the literal is never closed.

    `${ ... }` IS AN INTERPOLATED EXPRESSION, NOT LITERAL TEXT: its braces
    are matched, and a quote, a '//' or a nested template inside one does not
    end the literal. Taking the first backtick after the opener as the closer
    -- what this scanner did until the cycle-9 re-review -- ends the literal
    in the MIDDLE of `a${ f("`") }b`, leaves a stray quote behind it, and
    blank_strings blanks the rest of the line, token and all.

    An unclosed template runs to end of file, and THAT direction is safe:
    template text is copied VERBATIM, so it hides nothing from a prohibition
    rule. What it loses is the states after it, so it is COUNTED as
    EDGE-TEMPLATE-UNTERMINATED rather than assumed not to happen."""
    n = len(src)
    j = i + 1
    while j < n:
        ch = src[j]
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if ch == '`':
            return j + 1
        if ch == '$' and j + 1 < n and src[j + 1] == '{':
            if b is not None:
                b("EDGE-TEMPLATE-INTERPOLATION")
            j += 2
            depth = 1
            while j < n and depth > 0:
                d = src[j]
                if d == '\\' and j + 1 < n:
                    j += 2
                    continue
                if d == '"' or d == "'":
                    q = d
                    j += 1
                    while j < n:
                        if src[j] == '\\' and j + 1 < n:
                            j += 2
                            continue
                        if src[j] == q:
                            j += 1
                            break
                        j += 1
                    continue
                if d == '`':
                    j = scan_template(src, j, b)
                    continue
                if d == '{':
                    depth += 1
                elif d == '}':
                    depth -= 1
                j += 1
            continue
        j += 1
    if b is not None:
        b("EDGE-TEMPLATE-UNTERMINATED")
    return n


def _es_strip(src, do_comments, do_strings, cnt=None):
    """THE ONE ECMAScript SCANNER, in two blanking modes.

    do_comments  comment text -> spaces, STRING LITERALS INTACT
    do_strings   string CONTENT -> spaces, quotes kept, comments not touched

    ONE LOOP, NOT TWO. Until cycle 9 blank_comments() and blank_strings() each
    carried their own copy of the regex/template/paren decision, and a
    decision held in two places is a decision that disagrees with itself the
    first time one copy is edited. The two exported names below are thin
    wrappers; there is one implementation.

    REGEX and TEMPLATE literals are copied VERBATIM in both modes and read as
    neither code nor comment, so a quote or a '//' inside one changes no
    state. Pass a dict as `cnt` and the SAME SINGLE LOOP reports how many
    times each state was entered and each transition taken; a census written
    as a second loop is a second thing to keep in step, which is the defect
    MIT-QML-13 exists to retire.

    LENGTH- AND LINE-PRESERVING BY CONSTRUCTION, including across a
    multi-line string: a blanked character becomes a space UNLESS it is a
    line terminator, which is emitted unchanged."""
    def b(k):
        if cnt is not None:
            cnt[k] = cnt.get(k, 0) + 1
    out = []
    i, n = 0, len(src)
    prev_ch, prev_word, gap, after_dot = None, "", False, False
    parens, paren_word, doubled = [], None, False
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            end = scan_string(src, i)
            if end is not None:
                q = c
                b("STATE-STRING-DOUBLE" if q == '"' else "STATE-STRING-SINGLE")
                # UNITS: ONE PER LITERAL. This bumps once for a literal whose
                # text contains a terminator, however many lines it crosses.
                # The awk scanner counts the SAME NAME ONCE PER LINE on which a
                # literal is still open, so 4 there is 2 here and neither is
                # wrong. Cycle-9 re-review #2 recorded that this mismatch was
                # "stated NOWHERE", confirmed by three reviewers independently;
                # it is stated here, at the other bump site, and MEASURED on
                # every run against tools/fixtures/es_scanner_divergence.expected.
                if any(ch in LINE_TERM for ch in src[i:end]):
                    b("EDGE-STRING-SPANS-LINES")
                out.append(q)
                k = i + 1
                while k < end - 1:
                    ch = src[k]
                    if ch == '\\' and k + 1 < end - 1:
                        b("EDGE-STRING-ESCAPE")
                        if do_strings:
                            # A LINE TERMINATOR SURVIVES ITS OWN ESCAPE. `\\`
                            # before a newline is a LineContinuation (and, in
                            # C++, a phase-2 splice); blanking BOTH characters
                            # deletes the newline and this function stops being
                            # line-preserving -- every line number taken out of
                            # the transformed text then shifts. Measured on
                            # tools/fixtures/strip_c.fixture: 89 lines in, 87
                            # out, and it went unseen because that fixture is
                            # in the SHELL scanner corpus and not this one.
                            out.append(' ')
                            out.append(src[k + 1] if src[k + 1] in LINE_TERM else ' ')
                        else:
                            out.append(src[k]); out.append(src[k + 1])
                        k += 2
                        continue
                    if src[k:k + 2] == '//' or src[k:k + 2] == '/*':
                        b("EDGE-COMMENT-MARKER-INSIDE-STRING")
                    if do_strings and ch not in LINE_TERM:
                        out.append(' ')
                    else:
                        out.append(ch)
                    k += 1
                out.append(src[end - 1])
                b("EDGE-STRING-CLOSED")
                i = end
                prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                continue
            # A quote that closes NOWHERE is a typo, not a literal. Emit it as
            # an ordinary character and keep scanning: blanking to end of file
            # on a typo is how a stripper blinds a whole file.
            b("EDGE-STRING-UNTERMINATED-AT-EOF")
        if c == '`':
            b("STATE-TEMPLATE-LITERAL")
            j = scan_template(src, i, b)
            out.append(src[i:j]); i = j
            prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '/':
            b("STATE-LINE-COMMENT")
            j = i
            while j < n and src[j] not in LINE_TERM:
                j += 1
            if j < n and src[j] != '\n':
                b("EDGE-COMMENT-EXOTIC-TERMINATOR")
            out.append(' ' * (j - i)); i = j
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '*':
            b("STATE-BLOCK-COMMENT")
            out.append(' '); out.append(' '); i += 2
            spans = False
            while i < n and not (src[i] == '*' and i + 1 < n and src[i + 1] == '/'):
                if src[i] in LINE_TERM:
                    spans = True
                out.append(src[i] if src[i] in LINE_TERM else ' '); i += 1
            if spans:
                b("EDGE-BLOCK-SPANS-LINES")
            if i < n:
                out.append(' '); out.append(' '); i += 2
            else:
                b("EDGE-BLOCK-UNTERMINATED")
            continue
        if c == '/':
            if rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
                j, cls_slash = scan_regex(src, i)
                if j is not None:
                    b("STATE-REGEX-LITERAL")
                    if prev_ch == ')':
                        b("EDGE-REGEX-AFTER-CONTROL-PAREN")
                    if cls_slash:
                        b("EDGE-REGEX-CHAR-CLASS")
                    out.append(src[i:j]); i = j
                    prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                    continue
                b("EDGE-REGEX-NEWLINE-ABORTED")
            elif prev_ch == ')':
                b("EDGE-DIVISION-AFTER-CALL-PAREN")
            elif prev_ch in "+-" and doubled:
                b("EDGE-DIVISION-AFTER-INCREMENT")
        if c not in WS:
            b("STATE-OUTSIDE")
            if c.isalnum() or c in "_$":
                if gap or not prev_word:
                    prev_word = c
                    after_dot = (prev_ch == '.')
                else:
                    prev_word = prev_word + c
                doubled = False
            else:
                if c == '(':
                    parens.append(prev_word)
                elif c == ')':
                    paren_word = parens.pop() if parens else None
                doubled = (c in "+-" and prev_ch == c)
                prev_word = ""
                after_dot = False
            prev_ch = c
            gap = False
        else:
            # A WORD ENDS AT WHITESPACE. Without this the accumulator ran
            # every word since the last punctuation together, so
            # `else return /re/` produced prev_word == "elsereturn", which is
            # in no keyword set and read the regex as a division -- the
            # second trigger of the cycle-9 re-review's H1.
            gap = True
        out.append(c); i += 1
    return "".join(out)


def blank_comments(src, cnt=None):
    """Comments -> spaces, line terminators preserved, STRING LITERALS INTACT."""
    return _es_strip(src, True, False, cnt)


def blank_strings(src):
    """String CONTENT -> spaces (quotes and line terminators kept). Runs on
    blank_comments() output, where regex and template literals survive."""
    return _es_strip(src, False, True)

def match_close(s, i, op='(', cl=')'):
    """Index of the closer matching the opener at s[i]. -1 if unbalanced."""
    depth = 0
    while i < len(s):
        if s[i] in '([{': depth += 1
        elif s[i] in ')]}':
            depth -= 1
            if depth == 0: return i
        i += 1
    return -1

def split_args(s):
    """Top-level comma split of an argument list body."""
    out, cur, depth = [], [], 0
    for ch in s:
        if ch in '([{': depth += 1
        elif ch in ')]}': depth -= 1
        if ch == ',' and depth == 0:
            out.append("".join(cur)); cur = []
        else:
            cur.append(ch)
    if "".join(cur).strip(): out.append("".join(cur))
    return [a.strip() for a in out]

def parse_exceptions(text, label):
    out = set()
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"): continue
        parts = line.split("|")
        if len(parts) != 3:
            fail("%s exception malformed (want file|what|reason): %s" % (label, line)); continue
        f, what, why = (p.strip() for p in parts)
        if not why:
            fail("%s exception for %s / %s carries no reason; an exception without a reason is a FAIL"
                 % (label, f, what)); continue
        out.add((f, what))
    return out

fr32_exc = parse_exceptions(exc32, "FR-32")
fr33_exc = parse_exceptions(exc33, "FR-33")

for p, why in ((qml_dir,   "the QML tree"),
               (sc_h,      "SearchController.h -- the reporter property list is parsed from it"),
               (sc_c,      "SearchController.cpp -- the initiator closure is derived from it"),
               (allowlist, "QmlSurfaceAllowlist.h -- the QML-visible name list is read from it")):
    if not os.path.exists(p):
        fail("FR-32: %s is missing (%s). This gate FAILS on absence; it never skips (AC-12.5a(4))."
             % (rel(p), why))
if findings: emit_and_exit()

qfiles = []
for dirpath, _d, filenames in os.walk(qml_dir):
    for fn in sorted(filenames):
        if fn.endswith(".qml"): qfiles.append(os.path.join(dirpath, fn))
qfiles.sort()
if not qfiles:
    fail("FR-32: zero .qml files under %s -- a gate that passes when it can see nothing is the exact "
         "failure AC-12.5a(4) was written against" % rel(qml_dir)); emit_and_exit()

# ---- MIT-QML-13(b1), THIS BLOCK'S OWN STRIPPERS -------------------------
#
# The same assertion the shell makes for strip_comments() and the FR-27 block
# makes for its pair, over THIS block's corpus -- every .qml plus the three
# named C++ files it parses, plus the (b2) fixture. A THIRD corpus, and it is
# stated rather than borrowed: the shell's is qml/ + SearchController.cpp +
# the fixture and the FR-27 block's is qml/ + AppGraph.cpp + the fixture, so
# no one of the three may be described as "the same corpus" as another.
# STRONGER THAN LINE-PRESERVATION, and it has to be: classify_context()
# locates a token's binding context by comparing BYTE OFFSETS into the
# transformed text, and blank_strings() is applied ON TOP OF blank_comments()
# for the reporter scan. A transformation that shortened either text would
# silently re-attribute occurrences to the wrong context -- which is the one
# thing this whole block is about.
#
# THE NON-VACUITY GUARD IS A SHAPE CENSUS, NEVER A FILE COUNT (v1.9.3
# §7.12.1): `b1_n < 20` measured volume where the property needs
# discrimination, and a corpus of 20 files containing none of the shape is
# the "empty or gutted corpus" its own message warned about.
b1_n = 0
b1_cnt = dict.fromkeys(PY_SHAPES, 0)
for b1_f in qfiles + [sc_h, sc_c, allowlist, fixture_qml, fixture_js, fixture_js_eof]:
    b1_raw = read(b1_f)
    b1_bc  = blank_comments(b1_raw, b1_cnt)
    b1_bs  = blank_strings(b1_bc)
    if len(b1_bc) != len(b1_raw) or b1_bc.count("\n") != b1_raw.count("\n"):
        fail("MIT-QML-13(b1): blank_comments() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out). Every context boundary in this block is a byte offset "
             "into that text, so a shortened transform re-attributes occurrences in silence."
             % (rel(b1_f), len(b1_raw), b1_raw.count("\n"), len(b1_bc), b1_bc.count("\n")))
    if len(b1_bs) != len(b1_bc) or b1_bs.count("\n") != b1_bc.count("\n"):
        fail("MIT-QML-13(b1): blank_strings() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out); it must blank string CONTENT one space per character "
             "and keep every offset." % (rel(b1_f), len(b1_bc), b1_bc.count("\n"), len(b1_bs), b1_bs.count("\n")))
    b1_n += 1
b1_undeclared = sorted(set(b1_cnt) - set(PY_SHAPES))
if b1_undeclared:
    fail("MIT-QML-13(b1): blank_comments() counted state(s) PY_SHAPES does not declare: %s. The census and "
         "the scanner have drifted; declare them, then give the corpus a case for each."
         % ", ".join(b1_undeclared))
b1_zero = sorted(k for k in PY_SHAPES if b1_cnt.get(k, 0) == 0)
if b1_zero:
    fail("MIT-QML-13(b1): the corpus just measured (%d file(s)) contains NO INSTANCE of: %s. The invariance "
         "held over a corpus that cannot exhibit its own failure, which is not a measurement "
         "(THREAT_MODEL v1.9.3 §7.12.1). Restore tools/fixtures/strip_comments.fixture to this corpus, or "
         "add a case for a state the scanner has newly learned." % (b1_n, ", ".join(b1_zero)))
if findings: emit_and_exit()
print("note: MIT-QML-13(b1) FR-32 block: blank_comments/blank_strings are byte- and line-preserving over "
      "all %d file(s) in this block's corpus, and that corpus contains at least one instance of each of "
      "the %d states and transitions they implement" % (b1_n, len(PY_SHAPES)))

def split_functions(path):
    """{Class::name: brace-matched body} for every out-of-line definition.
    Paren-matched rather than regex-matched, so a default argument or a
    constructor initialiser list cannot truncate a body and hide its calls."""
    code = blank_comments(read(path))
    out = {}
    for m in re.finditer(r'\b([A-Za-z_][A-Za-z0-9_]*)::([~A-Za-z_][A-Za-z0-9_]*)\s*\(', code):
        # A DEFINITION, not a call: the qualified name must open the
        # statement, so `QueryPolicy::backoffSeconds(n, r)` inside a body is
        # not mistaken for one.
        ls = code.rfind('\n', 0, m.start()) + 1
        if re.search(r'[;=(,]\s*$', code[ls:m.start()]):
            continue
        i = m.end() - 1
        j = match_close(code, i)
        if j < 0:
            continue
        k, n = j + 1, len(code)
        while k < n and code[k] not in '{;':
            k += 1
        if k >= n or code[k] != '{':
            continue                      # a declaration, not a definition
        e = match_close(code, k)
        if e < 0:
            continue
        out["%s::%s" % (m.group(1), m.group(2))] = code[k:e+1]
    return out

cpp_paths = []
for dirpath, _d, filenames in os.walk(src_dir):
    for fn in sorted(filenames):
        if fn.endswith(".cpp") or fn.endswith(".h"):
            cpp_paths.append(os.path.join(dirpath, fn))
cpp_paths.sort()
all_funcs = {}
for p in cpp_paths:
    for k, v in split_functions(p).items():
        all_funcs.setdefault(k, "")
        all_funcs[k] += v

sc_funcs = {k.split("::", 1)[1]: v for k, v in all_funcs.items() if k.startswith("SearchController::")}
if not sc_funcs:
    fail("FR-32: zero SearchController function bodies parsed -- the parser has drifted "
         "(AC-13.8a property 5: parser drift is LOUD, never a silent pass)"); emit_and_exit()

# ---- step 1: SEED ------------------------------------------------------
seed = sorted(k for k, b in all_funcs.items() if "m_client->request(" in b)
if not seed:
    fail("FR-32 property 2 step 1: zero `m_client->request(` call sites found under %s -- the seed "
         "derivation has drifted. A gate whose seed set is empty declares every surface "
         "obligation-free, which is BUG-11 with a green gate on top." % rel(src_dir)); emit_and_exit()
closure = set(k.split("::", 1)[1] for k in seed if k.startswith("SearchController::"))
if not closure:
    fail("FR-32 property 2 step 1: `m_client->request(` is called from no SearchController member "
         "(%s); the closure is scoped to that class and would be empty." % ", ".join(seed))
    emit_and_exit()

def calls_any(body, names):
    for nm in names:
        if re.search(r'(?<![A-Za-z0-9_.>])%s\s*\(' % re.escape(nm), body): return True
        if re.search(r'this\s*->\s*%s\s*\(' % re.escape(nm), body): return True
    return False

# ---- steps 2+3, iterated together to a joint fixpoint -------------------
sc_all = blank_comments(read(sc_c))
edges = []
# AN UNREADABLE m_settings EDGE IS UNCLASSIFIED, AND UNCLASSIFIED IS A FAIL
# (cycle-6 stage-5 G2). Until v1.9.0 this loop read `if len(args) < 4 ... :
# continue`, so the 3-ARGUMENT form
#     connect(m_settings, &AppSettings::XChanged, [this]() { ... });
# -- ordinary, idiomatic, and the shortest edit anyone would reach for -- was
# SILENTLY SKIPPED, which DROPS SettingsPage OUT OF THE OBLIGATION SET
# ENTIRELY: the page this cycle added a surface to, reached by the exact edge
# step 3 exists to follow. Same for `this->m_settings`, which
# `.startswith("m_settings")` never matched. The sender test is now a token
# match anywhere in the first argument, the 3-, 4- and 5-argument forms are
# each read, and any other arity FAILS with the text it could not read.
for m in re.finditer(r'(?<![A-Za-z0-9_])connect\s*\(', sc_all):
    i = m.end() - 1
    j = match_close(sc_all, i)
    if j < 0:
        continue
    args = split_args(sc_all[i+1:j])
    if not args or not re.search(r'(?<![A-Za-z0-9_])m_settings(?![A-Za-z0-9_])', args[0]):
        continue
    raw = " ".join(sc_all[i+1:j].split())[:110]
    # 3-arg: (sender, signal, functor). 4-arg: (sender, signal, receiver,
    # method). 5-arg: the same plus Qt::ConnectionType.
    if len(args) == 3:
        target = args[2]
    elif len(args) in (4, 5):
        recv = args[2].strip()
        if not re.match(r'^(?:this|[A-Za-z_][A-Za-z0-9_]*(?:\s*(?:->|\.|::)\s*[A-Za-z_][A-Za-z0-9_]*)*)$',
                        recv):
            fail("FR-32 property 2 step 3: a connect() on m_settings whose RECEIVER argument could not "
                 "be read (`%s`). An AppSettings edge this parser cannot classify is a FAIL, never a "
                 "pass: an unreadable edge is how SettingsPage was missed.\n      connect(%s)"
                 % (recv[:60], raw))
            continue
        target = args[3]
    else:
        fail("FR-32 property 2 step 3: a connect() on m_settings with %d argument(s) -- this parser "
             "reads the 3-, 4- and 5-argument forms and NOTHING ELSE. An m_settings edge whose SHAPE "
             "cannot be read is UNCLASSIFIED, and unclassified is a FAIL, never a silent skip: the "
             "silent skip is what dropped SettingsPage out of the obligation set.\n"
             "      could not read: connect(%s)" % (len(args), raw))
        continue
    sm = re.match(r'&\s*AppSettings::([A-Za-z_][A-Za-z0-9_]*)\s*$', args[1])
    if not sm:
        fail("FR-32 property 2 step 3: a connect() on m_settings whose SIGNAL argument could not be "
             "read (`%s`). An AppSettings edge this parser cannot classify is a FAIL, never a pass.\n"
             "      connect(%s)" % (args[1][:60], raw))
        continue
    edges.append((sm.group(1), target))
if not edges:
    fail("FR-32 property 2 step 3: no `connect(m_settings, &AppSettings::...)` edge parsed out of %s. "
         "That edge is exactly how SettingsPage was missed; a parser that cannot see it reproduces the "
         "defect." % rel(sc_c))

init_props = set()
changed = True
while changed:
    changed = False
    for nm in sorted(set(sc_funcs) - closure):
        if calls_any(sc_funcs[nm], closure):
            closure.add(nm); changed = True
    for sig, target in edges:
        if not sig.endswith("Changed"):
            fail("FR-32 property 2 step 3: AppSettings::%s is connected but is not a <prop>Changed "
                 "signal; it cannot be classified, and an unclassified edge is a FAIL." % sig)
            continue
        prop = sig[:-len("Changed")]
        if prop in init_props: continue
        sm = re.match(r'&\s*SearchController::([A-Za-z_][A-Za-z0-9_]*)\s*$', target)
        if sm:
            if sm.group(1) in closure:
                init_props.add(prop); changed = True
            continue
        if target.lstrip().startswith("["):
            if calls_any(target, closure):
                init_props.add(prop); changed = True
            continue
        fail("FR-32 property 2 step 3: the slot of AppSettings::%s could not be classified (`%s`). "
             "A writable AppSettings property whose connect target cannot be read is a FAIL."
             % (sig, target[:60]))
    if init_props:
        for nm in sorted(set(sc_funcs) - closure):
            b = sc_funcs[nm]
            hit = any(re.search(r'm_settings\s*->\s*set%s%s\s*\(' % (p[0].upper(), re.escape(p[1:])), b)
                      for p in init_props)
            if not hit and re.search(r'm_settings\s*->\s*resetAll\s*\(', b): hit = True
            if hit:
                closure.add(nm); changed = True

# ---- step 4: the QML-VISIBLE initiator set -------------------------------
al = blank_comments(read(allowlist))
def allow_names(cls, kind):
    m = re.search(r'className\s*==\s*"%s"\s*\)?\s*\{(.*?)\n    \}' % re.escape(cls), al, re.S)
    if not m: return None
    m2 = re.search(r'\*%s\s*=\s*names\(((?:\s*"[^"]*")+)\s*\)' % kind, m.group(1), re.S)
    if not m2: return None
    return set("".join(re.findall(r'"([^"]*)"', m2.group(1))).split())

al_methods = allow_names("SearchController", "methods")
al_props   = allow_names("AppSettings", "writableProps")
if al_methods is None or al_props is None:
    fail("FR-32 property 2 step 4: could not parse the SearchController method list and/or the "
         "AppSettings writable-property list out of %s -- the allowlist parser has drifted. This gate "
         "will not fall back to a hand list (AC-13.8a(2))." % rel(allowlist)); emit_and_exit()

for nm in sorted(al_methods):
    if nm not in sc_funcs:
        fail("FR-32 property 5: the allowlisted SearchController method '%s' has no locatable body in "
             "%s, so it cannot be classified as initiating or not. A member that is not classified is "
             "a FAIL." % (nm, rel(sc_c)))

qml_init_methods = sorted(closure & al_methods)
qml_init_props   = sorted(init_props & al_props)
if not qml_init_methods and not qml_init_props:
    fail("FR-32 property 5: the derived QML-visible initiator set is EMPTY, so every surface would "
         "carry no obligation and this gate would pass on a tree in which nothing reports anything.")
    emit_and_exit()

# ---- property 3: the REPORTER predicate, symmetric ----------------------
OUTCOME_BEARING = {
    "state":          "the state machine's verdict on the search",
    "lastErrorClass": "which way it failed",
    "lastErrorText":  "the rendered statement of the failure",
    "retryPending":   "whether a refusal is still in force",
    "retryWaitText":  "how long that refusal has left to run",
}
NOT_OUTCOME_BEARING = {
    "busy":              "progress, not outcome",
    "offlineResults":    "a fallback fact, not a verdict on the search just started",
    "centreMode":        "where, not what happened",
    "centreLat":         "where, not what happened",
    "centreLon":         "where, not what happened",
    "hasCentre":         "where, not what happened",
    "distancesFromMapCentre": "where distances are measured from, not what happened",
    "radiusMetres":      "an input",
    "dataFetchedAtUtc":  "an age",
    "storageResetCount": "a different event entirely (MIT-STO-05)",
    "lastManualOutcome": "BUG-29 / ADR-057, cycle 11. IT REPORTS THE OUTCOME OF THE ACTION, NOT "
                         "THE OUTCOME OF THE SEARCH, and the difference is exactly what this table "
                         "partitions. ManualIssued is latched at the moment request() is admitted "
                         "and is NEVER revised by what comes back: the query can succeed, return "
                         "nothing, time out, be rate-limited or be cancelled and this property "
                         "still reads ManualIssued. So a surface that initiated a search and "
                         "rendered ONLY this would have said nothing whatever about how the search "
                         "went -- which is the cycle-6 headline defect (MIT-QML-11(f3)) arriving "
                         "by a new route, and crediting it here is what would let it in. Its "
                         "DECLINE values are informative, and they are informative about a search "
                         "THAT NEVER HAPPENED; the five names in the other table remain the whole "
                         "of what reporting a search outcome means. Classified NOT outcome-bearing "
                         "DELIBERATELY, not by default",
}
sch = blank_comments(read(sc_h))
declared_props = re.findall(
    r'Q_PROPERTY\s*\(\s*[A-Za-z_][A-Za-z0-9_:<>\s*&]*?\s+([A-Za-z_][A-Za-z0-9_]*)\s+READ', sch)
if not declared_props:
    fail("FR-32 property 3: zero Q_PROPERTY declarations parsed out of %s -- parser drift" % rel(sc_h))
    emit_and_exit()
for p in declared_props:
    if p not in OUTCOME_BEARING and p not in NOT_OUTCOME_BEARING:
        fail("FR-32 property 3: SearchController's Q_PROPERTY '%s' is not classified as outcome-bearing "
             "or not. Add it to one of the two tables in this gate WITH A REASON. An unclassified "
             "property is a FAIL: a new outcome-bearing property nobody classified would let a surface "
             "satisfy this gate by reading something that says nothing." % p)
reporter_names = sorted(set(declared_props) & set(OUTCOME_BEARING))
if not reporter_names:
    fail("FR-32 property 3: no outcome-bearing property survives on SearchController; the subset test "
         "would be vacuous"); emit_and_exit()

# ---- property 3, part 2: the CREDITING CONTEXT -- MIT-QML-11(f) ---------
#
# WHY THIS EXISTS, and it is the cycle-6 stage-5 headline (G2/E4;
# THREAT_MODEL v1.9.1 §7.11.4; ARCHITECTURE v1.9.0 §19.3.3, which WITHDREW
# the v1.8.0 predicate). Until v1.9.0 a file "reported" iff its text read one
# of the names above off ToiletSearch, in ANY context. But `retryPending` is
# outcome-bearing AND AC-13.6a / MIT-POL-09(a)(d) COMPEL
# `enabled: !ToiletSearch.busy && !ToiletSearch.retryPending` on EVERY
# query-initiating control -- so the mandatory companion of every initiator
# satisfied the reporter predicate, and a page that starts a real Overpass
# query and renders nothing whatever about the outcome PASSED the gate
# written to stop exactly that. Measured: a synthetic AboutPage control in
# the pre-cycle-6 form (`enabled: !ToiletSearch.busy` + refresh()) was RED;
# the same control in the form THIS CYCLE REQUIRES was GREEN. And the
# argument that settles it is this project's own: MIT-QML-11(d)/T-Q30 exists
# BECAUSE "controls disabled with nothing on screen saying why" IS the
# defect -- so the gate credited as REPORTING precisely what stage 3 ruled is
# NOT a report.
#
# THE STANDING RULE, MIT-QML-11(f3), and it is the durable output:
#   No requirement of a cycle may be discharged by the artefact another
#   requirement of the same cycle compels.
# The one sentence the two tables below are generated from:
#   A TERM THAT GATES A CONTROL IS NEVER A REPORT ABOUT IT.
#
# The CONTEXT of an occurrence is the name of the INNERMOST ENCLOSING BINDING
# TARGET -- the `name:` whose value expression, ternary or `{ ... }` value
# block textually contains the token. Contexts are enumerated POSITIVELY,
# with a reason each, in the same two-table idiom this gate already uses for
# properties, and -- the clause that makes the rule durable -- A CONTEXT IN
# NEITHER TABLE IS A FAIL, exactly as an unclassified property is. The
# crediting table is DERIVED FROM THE TREE: every entry is a context in which
# a reporter name actually occurs in qml/ today, classified on its merits;
# nothing is listed because it might one day be useful.
CREDITING_CONTEXT = {
    "text":       "the one property in QtQuick/Silica whose value becomes GLYPHS. This is the "
                  "sentence itself; nothing else on this list is closer to the screen",
    "message":    "SearchOutcomeNote.message and StatusBanner.message are each bound to a "
                  "Label { text: } one hop up, in THIS repository's own components -- verified by "
                  "reading them, not assumed from the name",
    "savedText":  "ADR-032 §2 half B, added in cycle 7. SearchOutcomeNote.savedText is bound to a "
                  "Label { text: } one hop up -- SLOT 3 OF 4, between the DECLINE STATEMENT "
                  "(outcomeText, ADR-057, cycle 11) and waitText; it was slot 2 of 3 until that "
                  "insertion at rank 2 and this line said so for one cycle too long -- and "
                  "BannerNotes.savedText is the rank-4 keyed showing whose text becomes "
                  "StatusBanner.message and thence a Label { text: }. BOTH VERIFIED BY READING "
                  "THOSE COMPONENTS, NOT ASSUMED FROM THE NAME, which is the same standard the "
                  "'message' entry above records. It is a SENTENCE ABOUT THE RESULT SET with a "
                  "lifetime of its own, not a gate on a control: MIT-QML-11(f3)'s rule (a term that "
                  "gates a control is never a report about it) does not reach it. Classifying it "
                  "changes NO VERDICT today -- MapPage already reports through 'message' -- but a "
                  "context in NEITHER table is a FAIL, so the classification is the obligation",
    "waitText":   "SearchOutcomeNote.waitText -> the note's FOURTH Label { text: } since ADR-057 "
                  "put the decline statement at rank 2 in cycle 11 (it was the THIRD from ADR-032 "
                  "§2, which had put the saved-results qualifier in slot 2). It is LAST on purpose: "
                  "the order decides what MapPage's maxHeight clamp eats first. The remaining-time "
                  "sentence is the report during a backoff (ADR-023)",
    "errorText":  "BannerNotes.errorText (ADR-018) is one of the four keyed showings, and the "
                  "winning showing becomes StatusBanner.message -> Label { text: }",
    "hintText":   "Silica EmptyState's secondary RENDERED line -- a painted sentence, in a type "
                  "outside this tree, credited by name with that reason rather than by resolving "
                  "Silica",
    "actionText": "the RENDERED label of the banner's action and of the pulley's one FR-04 item -- "
                  "A BUTTON CAPTION, AND SINCE C10 (cycle 11) NOTHING ELSE. StatusBanner.actionText "
                  "and Silica EmptyState's actionText are the whole of its meaning in this tree; "
                  "the note's decline SENTENCE briefly carried this name and was renamed to "
                  "outcomeText precisely so that this entry is true without an exception. "
                  "AC-13.42 deliberately puts the countdown there: the user READS it. It is a text, "
                  "not a gate -- actionEnabled: is the gate and is in the other table",
    "outcomeText": "ADR-057 / BUG-29(a), added in cycle 11. SearchOutcomeNote.outcomeText is bound "
                  "to a Label { text: } one hop up -- SLOT 2 OF 4, between message and savedText -- "
                  "VERIFIED BY READING THAT COMPONENT, NOT ASSUMED FROM THE NAME, which is the "
                  "standard the 'message' and 'savedText' entries above record. It is A SENTENCE "
                  "ABOUT WHAT THE USER'S LAST TAP DID, with a lifetime of its own (withdrawn only "
                  "by the next manual action, by a request being issued, or by a cache clear), and "
                  "it is NOT a gate on a control: MIT-QML-11(f3)'s rule -- a term that gates a "
                  "control is never a report about it -- does not reach it, and the affordance "
                  "mirror on the map's query controls is byte-unchanged beside it. It is NOT the "
                  "button-caption 'actionText' above and names no control at all (OQ-81 is open); "
                  "the two meanings are why the rename happened. Classifying it changes NO VERDICT "
                  "today -- MapPage already reports through 'message' -- but a context in NEITHER "
                  "table is a FAIL, so the classification is the obligation",
}
NOT_CREDITING_CONTEXT = {
    "enabled":       "THIS IS THE HEADLINE. It is what a DISABLED control looks like, it puts no "
                     "sentence on the screen, and AC-13.6a/MIT-POL-09(a)(d) COMPEL the retryPending "
                     "conjunct here on every initiator -- so crediting it lets one cycle-6 "
                     "requirement be discharged by the artefact another cycle-6 requirement compels "
                     "(MIT-QML-11(f3))",
    "visible":       "decides WHETHER something appears, never WHAT IT SAYS -- and the sentence "
                     "whose visibility is gated typically never names the outcome. Excluded "
                     "OUTRIGHT rather than only on interactive items ((f2) asks for the narrower "
                     "rule): interactive-or-not is not textually decidable by a gate that resolves "
                     "no types (BUG-03 is this project's proof), and AC-13.5a compels a visible: "
                     "binding naming ToiletSearch.state on MapPage's noMarkersLabel in THIS SAME "
                     "CYCLE",
    "actionEnabled": "enabled: under another name (MainPage.qml:143 is literally the compelled "
                     "!ToiletSearch.retryPending gate). A rule defeated by a rename is not a rule",
    "actionVisible": "visible: under another name (MainPage.qml:315, the same compelled gate)",
    "opacity":       "a dimming. Same class as enabled:, expressed in alpha. (f2) names it",
    "color":         "a colour. NFR-07 contrast is not a statement, and a user who cannot see "
                     "colour gets nothing at all. (f2) names it",
    "on<Signal>":    "a signal handler: an imperative read is an ACTION, not a rendering. "
                     "`onClicked: { if (ToiletSearch.state === ...) }` reports nothing; what it "
                     "ASSIGNS TO may, and that assignment has its own context",
    "function":      "a function body, for the same reason as a signal handler",
    "<string literal>": "quoted text the parser can see and the runtime never evaluates. (f2) names "
                        "it; it is applied LEXICALLY by blank_strings() BEFORE context "
                        "classification, so it can never reach either table",
}
_ctx_both = set(CREDITING_CONTEXT) & set(NOT_CREDITING_CONTEXT)
if _ctx_both:
    fail("FR-32 property 3 part 2: context(s) %s appear in BOTH crediting tables. A context that is "
         "two things at once classifies nothing." % ", ".join(sorted(_ctx_both)))

# A context START is a binding target (`name:`, `property T name:`) or a
# `function name(`, taken at the start of a line or immediately after `{`,
# `}` or `;` so a one-line `Label { text: ToiletSearch.lastErrorText }` is
# read as a `text:` context and not as whatever preceded it. A ternary's
# `... : ...` never matches: the alternation requires an IDENTIFIER before
# the colon.
CTX_START = re.compile(
    r'(?:^|[{};])[ \t]*(?:readonly[ \t]+)?'
    r'(?:property[ \t]+[A-Za-z_][A-Za-z0-9_<>]*[ \t]+)?'
    r'([A-Za-z_][A-Za-z0-9_.]*)[ \t]*:'
    r'|(?:^|[{};])[ \t]*function[ \t]+([A-Za-z_][A-Za-z0-9_]*)[ \t]*\(', re.M)

def ctx_starts(t):
    out = []
    for m in CTX_START.finditer(t):
        if m.group(1) is not None: out.append((m.start(1), m.group(1)))
        else:                      out.append((m.start(2), "function " + m.group(2)))
    return out

def context_at(starts, off):
    nm = None
    for s, c in starts:
        if s <= off: nm = c
        else:        break
    return nm

def norm_context(name):
    """Fold the two PATTERN classes onto their table keys."""
    if name is None: return None
    if name.startswith("function "): return "function"
    if re.match(r'^on[A-Z]', name.split(".")[-1]): return "on<Signal>"
    return name

def decl_blocks(t, starts, name):
    """[(start, end)] of every binding whose target IS `name` -- the property's
    own declaration blocks, which are not reads of it."""
    out = []
    for k, (s, c) in enumerate(starts):
        if c == name:
            e = starts[k + 1][0] if k + 1 < len(starts) else len(t)
            out.append((s, e))
    return out

DECL_PREFIX = re.compile(
    r'(?:^|[{};])[ \t]*(?:readonly[ \t]+)?property[ \t]+[A-Za-z_][A-Za-z0-9_<>]*[ \t]+$')

def ctx_is_decl(t, starts, off):
    """Is the context ENCLOSING offset `off` a property DECLARATION
    (`property T name: ...`) rather than an ordinary binding (`name: ...`)?

    WHY THIS EXISTS (cycle-6 stage-5 re-review, the disclosed non-gating item
    in GATE-5). CTX_START gives `property string text:` and a Label's `text:`
    the SAME context name, so testing the crediting table first credited
        QtObject { property string text: ToiletSearch.lastErrorText }
    as a `text:` context -- a declaration whose value nothing in the file ever
    reads, i.e. exactly the DEAD BINDING the next branch is written to FAIL
    on. The class was disclosed, but the gate's own dead-binding FAIL made it
    look CLOSED, when it was closed only for names absent from the table.
    Deciding by POSITION rather than by name keeps both readings correct: an
    ordinary `text:` on a Label still credits through the table; a `text:`
    that is a declaration is resolved one hop like any other in-file property,
    and fails as a dead binding when nothing reads it."""
    s = None
    for st, _c in starts:
        if st <= off: s = st
        else:         break
    if s is None: return False
    a = t.rfind("\n", 0, s) + 1
    return DECL_PREFIX.search(t[a:s]) is not None

def classify_context(f, t, starts, name, chain, off=None):
    """-> (credits, verdict, why). verdict is 'ok' or 'FAIL'."""
    key = norm_context(name)
    if key is None:
        return (False, "FAIL", "the occurrence has no enclosing binding target at all")
    decl_here = (off is not None and "." not in key and ctx_is_decl(t, starts, off))
    if not decl_here:
        if key in CREDITING_CONTEXT:     return (True,  "ok", CREDITING_CONTEXT[key])
        if key in NOT_CREDITING_CONTEXT: return (False, "ok", NOT_CREDITING_CONTEXT[key])
    # ONE HOP, IN-FILE (ARCHITECTURE §19.3.3). A property DECLARED in the same
    # file is a RENAME of wherever it is read: MainPage's placeholderKind is
    # read only at `enabled: page.placeholderKind === ...`, so it inherits
    # enabled:'s verdict. Read NOWHERE in its own file, it is a DEAD BINDING
    # and a FAIL, not a pass.
    if "." not in key and re.search(
            r'(?:^|[{};])[ \t]*(?:readonly[ \t]+)?property[ \t]+[A-Za-z_][A-Za-z0-9_<>]*[ \t]+'
            r'%s(?![A-Za-z0-9_])' % re.escape(key), t, re.M):
        if key in chain:
            return (False, "FAIL", "the in-file property chain %s is CIRCULAR, so it resolves to no "
                                   "rendered context" % " -> ".join(chain + (key,)))
        skip = decl_blocks(t, starts, key)
        hops, credits = [], False
        for rm in re.finditer(r'(?<![A-Za-z0-9_])%s(?![A-Za-z0-9_])' % re.escape(key), t):
            if any(a <= rm.start() < b for a, b in skip): continue
            hname = context_at(starts, rm.start())
            hc, hv, hw = classify_context(f, t, starts, hname, chain + (key,), rm.start())
            if hv == "FAIL":
                return (False, "FAIL", "it is an in-file property whose read at offset %d is itself "
                                       "unclassifiable (%s)" % (rm.start(), hw))
            hops.append(norm_context(hname))
            if hc: credits = True
        if not hops:
            return (False, "FAIL", "it is a property DECLARED in this file and READ NOWHERE in it -- "
                                   "a dead binding, which is a FAIL and never a pass")
        return (credits, "ok", "an in-file property, resolved one hop to {%s}"
                               % ", ".join(sorted(set(hops))))
    if decl_here:
        return (False, "FAIL", "the occurrence is inside a PROPERTY DECLARATION whose name this file "
                               "declares nowhere this parser can see -- a declaration it cannot resolve "
                               "one hop is a dead binding, and a dead binding is a FAIL")
    return (False, "FAIL", "it is in neither crediting table")

# ---- attribution, up the FR-27 instantiation graph ----------------------
uses, n_uses = {}, 0
try:
    with open(edge_in, "r") as fh:
        for ln in fh:
            parts = ln.rstrip("\n").split("\t")
            if parts and parts[0] == "USES" and len(parts) == 3:
                uses.setdefault(parts[1], set()).add(parts[2]); n_uses += 1
except Exception as e:
    fail("FR-32: cannot read the FR-27 edge output (%s)" % e); emit_and_exit()
if n_uses < 1:
    fail("FR-32: the FR-27 edge output carries zero USES records, so the instantiation graph is empty "
         "and every capability would stay where its token is. Parser drift, not a pass."); emit_and_exit()

_cache = {}
def text_of(f):
    if f not in _cache: _cache[f] = blank_comments(read(f))
    return _cache[f]

# The reporter scan -- AND ONLY THE REPORTER SCAN -- reads the string-blanked
# text (MIT-QML-11(f2)). Every other clause keeps literals, deliberately.
_scache = {}
def text_nostr_of(f):
    if f not in _scache: _scache[f] = blank_strings(text_of(f))
    return _scache[f]

own_init, own_rep = {}, {}
ctx_seen_credit, ctx_seen_not, nc_by_file = {}, {}, {}
for f in qfiles:
    t = text_of(f)
    ini = any(re.search(r'ToiletSearch\s*\.\s*%s\s*\(' % re.escape(m), t) for m in qml_init_methods)
    if not ini:
        ini = any(re.search(r'AppSettings\s*\.\s*%s\s*=(?!=)' % re.escape(p), t) for p in qml_init_props)
    own_init[rel(f)] = ini

    # property 3 part 2: an occurrence credits only in a CREDITING CONTEXT,
    # and a file reports only if at least ONE crediting occurrence exists --
    # so a page carrying nothing but the compelled `enabled:` conjunct now
    # reports NOTHING, which is the G2 repair.
    ts = text_nostr_of(f)
    starts = ctx_starts(ts)
    credit, cred_here, notcred_here = False, {}, {}
    for r_ in reporter_names:
        for m in re.finditer(r'ToiletSearch\s*\.\s*%s(?![A-Za-z0-9_])' % re.escape(r_), ts):
            name = context_at(starts, m.start())
            ok, verdict, why = classify_context(rel(f), ts, starts, name, (), m.start())
            ln = ts.count("\n", 0, m.start()) + 1
            if verdict == "FAIL":
                fail("FR-32 property 3 / MIT-QML-11(f1) %s:%d: 'ToiletSearch.%s' occurs in the binding\n"
                     "      context '%s', and %s.\n"
                     "      Add that context to CREDITING_CONTEXT or NOT_CREDITING_CONTEXT in this gate\n"
                     "      WITH A REASON. Crediting contexts are enumerated POSITIVELY: an unclassified\n"
                     "      CONTEXT is a FAIL exactly as an unclassified PROPERTY is, because a context\n"
                     "      nobody classified is how `enabled:` came to count as a report."
                     % (rel(f), ln, r_, name if name else "<none>", why))
                continue
            key = norm_context(name)
            if ok:
                credit = True
                cred_here[key] = cred_here.get(key, 0) + 1
                ctx_seen_credit[key] = ctx_seen_credit.get(key, 0) + 1
            else:
                notcred_here[key] = notcred_here.get(key, 0) + 1
                ctx_seen_not[key] = ctx_seen_not.get(key, 0) + 1
    own_rep[rel(f)] = credit
    nc_by_file[rel(f)] = notcred_here

def propagate(own):
    got = dict(own); changed = True
    while changed:
        changed = False
        for u, provs in uses.items():
            if u not in got: continue
            for p in provs:
                if got.get(p) and not got[u]:
                    got[u] = True; changed = True
    return got

init_cap, rep_cap = propagate(own_init), propagate(own_rep)
surfaces = [rel(f) for f in qfiles
            if rel(f).startswith("qml/pages/") or rel(f).startswith("qml/cover/")
            or rel(f) == "qml/harbour-sailtoilet.qml"]
if not surfaces:
    fail("FR-32: the surface set is empty (qml/pages/, qml/cover/, qml/harbour-sailtoilet.qml)")
    emit_and_exit()

for s in sorted(surfaces):
    if init_cap.get(s) and not rep_cap.get(s) and (s, "search outcome") not in fr32_exc:
        nc = nc_by_file.get(s) or {}
        seen = ("      It DOES name one, %s time(s), but only in NON-CREDITING context(s): %s.\n"
                "      A term that GATES a control is never a report ABOUT it (MIT-QML-11(f)), and\n"
                "      AC-13.6a COMPELS the retryPending conjunct on every initiator -- so no\n"
                "      requirement of a cycle may be discharged by the artefact another requirement of\n"
                "      the same cycle compels. Reasons are in NOT_CREDITING_CONTEXT in this gate.\n"
                % (sum(nc.values()), ", ".join("%s (x%d)" % (k, v) for k, v in sorted(nc.items())))
                ) if nc else ""
        fail("FR-32 %s: this surface can INITIATE a search but reads no outcome-bearing property of\n"
             "      ToiletSearch (%s)\n"
             "      in a CREDITING CONTEXT (%s),\n"
             "      directly or through anything it instantiates.\n"
             "%s"
             "      That is BUG-11: the page that starts the search says nothing when the search fails,\n"
             "      and AC-13.1a is explicit that reporting it on ANOTHER page IS the defect."
             % (s, ", ".join(reporter_names), ", ".join(sorted(CREDITING_CONTEXT)), seen))

# ---- FR-33 companion rules ---------------------------------------------
for f in qfiles:
    for i, line in enumerate(text_of(f).splitlines(), 1):
        if "retryAvailableAtUtc" in line:
            fail("FR-33 R1 %s:%d: names 'retryAvailableAtUtc'. The deadline is C++-only (ADR-023, the\n"
                 "      cycle-5 tilesPaused precedent): a surface that cannot see it cannot compute a\n"
                 "      remaining time of its own, which is what makes AC-13.42 STRUCTURAL." % (rel(f), i))

BIND = re.compile(r'^\s*(?:readonly\s+)?(?:property\s+[A-Za-z_][A-Za-z0-9_<>]*\s+)?[A-Za-z_][A-Za-z0-9_.]*\s*:')
n_bindings = 0
for f in qfiles:
    lines = text_of(f).splitlines()
    starts = [i for i, ln in enumerate(lines) if BIND.match(ln)]
    n_bindings += len(starts)
    for k, i in enumerate(starts):
        j = starts[k + 1] if k + 1 < len(starts) else len(lines)
        block = "\n".join(lines[i:j])
        if "ClockService.nowUtc" in block and re.search(r'ToiletSearch\s*\.', block):
            key = " ".join(block.split())[:160]
            if any(e[0] == rel(f) and e[1] in key for e in fr33_exc): continue
            fail("FR-33 R2 %s:%d: a binding block names both a 'ToiletSearch.' token and\n"
                 "      'ClockService.nowUtc'. That is a controller deadline combined with a clock --\n"
                 "      a FOURTH renderer of a quantity that already disagreed with itself three ways\n"
                 "      (BUG-12). The one source is SearchController::retryWaitText().\n"
                 "      binding: %s" % (rel(f), i + 1, key))
if n_bindings < 50:
    fail("FR-33 R2: only %d QML binding block(s) seen across %d file(s) -- the binding splitter has "
         "drifted and R2 would be scanning almost nothing" % (n_bindings, len(qfiles)))

r3 = sorted(k for k, b in all_funcs.items()
            if "m_retryAvailableAtUtc" in b and re.search(r'(?<![A-Za-z0-9_])tr\s*\(', b))
if len(r3) != 1 or r3[0] != "SearchController::retryWaitText":
    fail("FR-33 R3: exactly ONE function body in src/ may contain both 'm_retryAvailableAtUtc' and a\n"
         "      tr( call, and it must be SearchController::retryWaitText. Found %d: %s.\n"
         "      Zero means the single source has been deleted or renamed and MIT-INP-05(e)'s named\n"
         "      exception now points at nothing; two means a second renderer exists, which is the\n"
         "      BUG-12 shape returning." % (len(r3), ", ".join(r3) or "(none)"))

if not os.path.isfile(note_qml):
    fail("FR-33 R4: %s does not exist. The FR-32 surface this cycle adds IS the thing being checked;\n"
         "      its absence is a FAIL, never a skip (MIT-QML-08(e))." % rel(note_qml))
else:
    nt = text_of(note_qml)
    for tok in ("Math.", "ClockService", "retryAvailableAtUtc"):
        n = nt.count(tok)
        if n != 0:
            fail("FR-33 R4 %s: names '%s' %d time(s); it must name it zero times. The note renders\n"
                 "      message and waitText VERBATIM -- no arithmetic, no /60, no rounding, no second\n"
                 "      unit (AC-13.42)." % (rel(note_qml), tok, n))

# ======================================================================
# MIT-POL-15(d) / FR-04 -- THE ESCAPE HATCH, GATE-PINNED (cycle-6 stage-5 G7)
# ======================================================================
#
# WHAT THE ROW REQUIRES, verbatim: "Gate-pinned: circleCovered/
# m_lastAnsweredKey appear in no function reachable from refresh()."
# MIT-POL-15's verification column asks for "(c)'s literal rule and (d)'s
# reachability rule, each shown failing on a synthetic violation"; (c) is
# above at the MIT-POL-15(c) block, and (d) DID NOT EXIST -- a live
# QueryPolicy::circleCovered(...) early-return inserted into refresh() left
# this script at exit 0, so FR-04 had NO enforcement at all. This is it.
#
# WHY (d) IS THE CLAUSE THAT MAKES (a)-(c) SAFE. US-15 teaches the app to
# DECLINE a manual centre change it already has the answer to. That is only
# acceptable because there remains one control the app never refuses:
# "The app never refuses to ask; it declines to ask again about a question it
# already has the answer to, and the user can always override." The override
# is refresh(). A coverage test or an answered-key test on the refresh() path
# would take the override away, and would do it invisibly -- FR-04 says a
# manual refresh ignores freshness ON PURPOSE.
#
# SCOPE, STATED WITH ITS REASON, because the scope is the whole argument:
#   SearchController members reachable BY DIRECT CALL from
#   SearchController::refresh(), transitively, PLUS every QueryPolicy::
#   static called from within that set, closed transitively over QueryPolicy.
# Narrower (SearchController only) would miss
# startQuery -> QueryPolicy::someHelper -> circleCovered, which is where the
# predicate actually lives. Wider (every function in src/) would drag in
# decideAuto, which calls circleCovered LEGITIMATELY -- decideAuto is the
# automatic path and has consulted coverage since 1.0.0 -- and the rule would
# fail on a correct tree, which is the fastest way to get a rule deleted.
# Today the reachable set is 11 SearchController members and 5 QueryPolicy
# statics, and decideAuto is in neither.
#
# NOT LINE-ORIENTED, per MIT-QML-13(d): every call test and every token test
# runs over the brace-matched BODY as one string with `\s` spanning newlines,
# so `QueryPolicy::` at the end of one line and `circleCovered(` at the start
# of the next is caught, as is `startQuery` split from its `(`. That single
# property is what would have caught MIT-NET-11(c2)'s line-split `->close()`
# in the sibling script.
#
# FAIL CLOSED, never a silent pass: no locatable refresh() body; a reachable
# set that is empty or is refresh() alone; or a QueryPolicy:: static called
# from the set whose body this parser cannot locate -- each is parser drift
# and each is a FAIL (AC-13.8a property 5, AC-12.5a(4)).
#
# RESIDUAL, stated here because a rule whose reach is not stated will be read
# as covering everything: the walk is TEXTUAL and follows DIRECT CALLS ONLY.
# It cannot follow a signal/slot connection, a QMetaObject::invokeMethod, a
# std::function or lambda stored and called later, a virtual dispatch, or a
# call into a third class (the predicate moved into GeoMath or a new helper
# would be invisible). split_functions() reads OUT-OF-LINE definitions, so a
# member defined INLINE IN A CLASS BODY is not in the corpus at all. And it
# pins two TOKEN SPELLINGS: renaming m_lastAnsweredKey, or re-implementing
# circleCovered's arithmetic under another name, defeats it. What it does
# buy is the shape the row actually names, and it now fails on it.
POL15D_TOKENS = ("circleCovered", "m_lastAnsweredKey")
pol15d_reach, pol15d_qp = set(), set()
if "refresh" not in sc_funcs:
    fail("MIT-POL-15(d)/FR-04: SearchController::refresh() has no locatable body in %s, so the set of\n"
         "      functions reachable from it cannot be computed and FR-04's escape hatch would be\n"
         "      unpinned. A gate that passes because it could not find its own entry point is parser\n"
         "      drift (AC-13.8a property 5), never a pass." % rel(sc_c))
else:
    pol15d_reach = set(["refresh"])
    ch = True
    while ch:
        ch = False
        for nm in sorted(set(sc_funcs) - pol15d_reach):
            if any(calls_any(sc_funcs[r], [nm]) for r in sorted(pol15d_reach)):
                pol15d_reach.add(nm); ch = True
    qp_funcs = {k.split("::", 1)[1]: v for k, v in all_funcs.items() if k.startswith("QueryPolicy::")}
    qp_missing = set()
    for r in sorted(pol15d_reach):
        for m in re.finditer(r'QueryPolicy\s*::\s*([A-Za-z_][A-Za-z0-9_]*)\s*\(', sc_funcs[r]):
            (pol15d_qp if m.group(1) in qp_funcs else qp_missing).add(m.group(1))
    ch = True
    while ch:
        ch = False
        for nm in sorted(set(qp_funcs) - pol15d_qp):
            if any(calls_any(qp_funcs[r], [nm]) for r in sorted(pol15d_qp)):
                pol15d_qp.add(nm); ch = True
    if len(pol15d_reach) < 2:
        fail("MIT-POL-15(d)/FR-04: the set reachable from SearchController::refresh() is %s -- empty or\n"
             "      refresh() alone. refresh() calls startQuery(true) and this gate knows it; a walk\n"
             "      that finds nothing has drifted, and a reachability rule over an empty set proves\n"
             "      nothing while printing green." % (" ".join(sorted(pol15d_reach)) or "EMPTY"))
    for nm in sorted(qp_missing):
        fail("MIT-POL-15(d)/FR-04: QueryPolicy::%s is called on the refresh() path but has no locatable\n"
             "      body in src/, so this rule cannot tell whether it names %s. A function on the\n"
             "      refresh() path that cannot be classified is a FAIL, never a pass."
             % (nm, "/".join(POL15D_TOKENS)))
    def _pol15d_hit(qual, body):
        for tok in POL15D_TOKENS:
            for m in re.finditer(r'(?<![A-Za-z0-9_])%s' % re.escape(tok), body):
                a = max(0, m.start() - 70)
                snip = " ".join(body[a:m.end() + 40].split())
                fail("MIT-POL-15(d)/FR-04: '%s' is named by %s, which IS REACHABLE from\n"
                     "      SearchController::refresh() by direct call. MIT-POL-15(d) pins the opposite:\n"
                     "      \"circleCovered/m_lastAnsweredKey appear in no function reachable from\n"
                     "      refresh()\" -- neither M1 (coverage) nor M2 (the answered-key window) may be\n"
                     "      consulted on that path. FR-04 says a manual refresh ignores freshness ON\n"
                     "      PURPOSE, and (d) is what makes US-15's declines safe to accept: the app never\n"
                     "      refuses to ask, and the user can always override. Reachable set walked:\n"
                     "      SearchController {%s}; QueryPolicy {%s}.\n"
                     "      at: ...%s..."
                     % (tok, qual, " ".join(sorted(pol15d_reach)), " ".join(sorted(pol15d_qp)), snip))
                break
    for nm in sorted(pol15d_reach):
        _pol15d_hit("SearchController::" + nm, sc_funcs[nm])
    for nm in sorted(pol15d_qp):
        _pol15d_hit("QueryPolicy::" + nm, qp_funcs[nm])

if len([s for s in surfaces if init_cap.get(s)]) < 1:
    fail("FR-32: no surface was attributed the initiate capability -- the attribution walk has drifted, "
         "and a gate that finds no initiators imposes no obligation on anyone")
if len([s for s in surfaces if rep_cap.get(s)]) < 1:
    fail("FR-32: no surface was attributed the report capability -- parser drift")

for m in findings: print("FAIL: " + m)
if not findings:
    print("note: FR-32 initiator surface(s): %s"
          % ", ".join(s for s in sorted(surfaces) if init_cap.get(s)))
    print("note: FR-32 derived QML-visible initiators: methods {%s}; AppSettings propert(ies) {%s}"
          % (", ".join(qml_init_methods), ", ".join(qml_init_props)))
    print("note: FR-32 SearchController initiator closure (%d): %s" % (len(closure), " ".join(sorted(closure))))
    print("note: FR-32 outcome-bearing propert(ies): %s" % ", ".join(reporter_names))
    print("note: FR-32 crediting context(s) seen in qml/: %s"
          % ("; ".join("%s x%d" % (k, v) for k, v in sorted(ctx_seen_credit.items())) or "(none)"))
    print("note: FR-32 non-crediting context(s) seen and IGNORED (MIT-QML-11(f)): %s"
          % ("; ".join("%s x%d" % (k, v) for k, v in sorted(ctx_seen_not.items())) or "(none)"))
    print("note: MIT-POL-15(d)/FR-04 reachability: SearchController member(s) reachable from refresh() "
          "(%d): %s" % (len(pol15d_reach), " ".join(sorted(pol15d_reach))))
    print("note: MIT-POL-15(d)/FR-04 reachability: QueryPolicy static(s) on that path (%d): %s; neither "
          "%s is named by any of them"
          % (len(pol15d_qp), " ".join(sorted(pol15d_qp)) or "(none)", " nor ".join(POL15D_TOKENS)))
    print("note: FR-32 %d instantiation edge(s), %d binding block(s), %d surface(s); FR-32 exception "
          "list is %s, FR-33 carries %d enumerated exception(s)"
          % (n_uses, n_bindings, len(surfaces),
             "EMPTY" if not fr32_exc else "%d entr(ies)" % len(fr32_exc), len(fr33_exc)))
    print("note: FR-32/FR-33 verifies that every SURFACE which can initiate a query also reads an")
    print("      outcome-bearing property, and that no surface computes a remaining time. It does NOT")
    print("      verify that the outcome is VISIBLE, LEGIBLE, UN-OCCLUDED, uncovered, shown at the")
    print("      right MOMENT, or on the screen the user is looking at; that any binding evaluates")
    print("      without a JS error; that the rendered number is correct; or anything about C++")
    print("      BEHAVIOUR. Those are AC-13.2a, AC-13.3a, tst_searchcontroller and the device checklist.")
    # AC-13.8a also requires this residual to be carried into RELEASE_GATE.md.
    # MEASURED HERE, NOT ASSERTED: the sentence that stood at the head of this
    # note said 'RELEASE_GATE.md owns the entry too' -- a FORWARD OBLIGATION
    # written in the PRESENT TENSE, and the document carried no FR-32,
    # ADR-022, AC-13.8a or MIT-QML-11 reference at all. Writing that entry is
    # stage 7's, not this gate's, so this is a computed note and never a FAIL;
    # computing it is what stops it going stale in either direction.
    rg_path = os.path.join(root, "docs", "pipeline", "RELEASE_GATE.md")
    rg_terms = ["FR-32", "ADR-022", "AC-13.8a", "MIT-QML-11"]
    rg_seen = []
    try:
        with open(rg_path, "r", errors="replace") as _fh: rg_txt = _fh.read()
        rg_seen = [t for t in rg_terms if t in rg_txt]
        rg_state = ("names " + ", ".join(rg_seen)) if rg_seen else "names NONE of " + ", ".join(rg_terms)
    except Exception:
        rg_state = "is ABSENT"
    # THE TRAILING CLAUSE BRANCHES ON WHAT WAS MEASURED, and until cycle 7 it
    # did not: "so the entry is an OPEN OBLIGATION ON STAGE 7, not a thing
    # that exists" was printed UNCONDITIONALLY on both branches, INSIDE a
    # block whose own comment says computing it "is what stops it going stale
    # in either direction". It had gone false in TWO ways at once -- the entry
    # now EXISTS in that file, and the stage the sentence addressed is over.
    # A computed measurement with a hard-coded conclusion is not a
    # measurement. The stage name is dropped rather than advanced: a gate that
    # names a stage goes stale on the calendar, and what is being reported is
    # whether the entry is there, which is stage-neutral. WHAT IS MEASURED IS
    # UNCHANGED -- the same four terms, in the same file, the same way.
    rg_clause = ("entry EXISTS in that file and this note records it as PRESENT"
                 if rg_seen else
                 "entry is an OPEN OBLIGATION, not a thing that exists")
    print("note: RESIDUAL (AC-13.8a's closing clause).")
    print("      AC-13.8a says this residual is also to be carried in docs/pipeline/RELEASE_GATE.md.")
    print("      MEASURED ON THIS RUN: that file %s -- so the" % rg_state)
    print("      %s. This line is computed rather than" % rg_clause)
    print("      written down, because the sentence it replaces stated the obligation in the PRESENT")
    print("      TENSE and was therefore false in the file that carries the gate it describes.")
    print("      THE ONE SENTENCE, and it is the one AC-13.8a actually needs in writing: THE FR-32")
    print("      GATE PROVES A NAMING RELATION, NOT A RENDERING RELATION. It can prove that a surface's")
    print("      text mentions an outcome-bearing property in a crediting context. It CANNOT prove that")
    print("      anything is PAINTED. Only AC-13.3a's stage-9 device photograph proves that -- the same")
    print("      split MIT-QML-07(g) states for the ODbL badge ('the gate proves structure; only the")
    print("      photo proves rendering'), and this gate is to be read the same way. Its value is that")
    print("      it FORCES A HUMAN TO LOOK AT A NEW INITIATOR (MIT-QML-09(b)'s idiom); it is NOT, and")
    print("      must never be described as, proof that BUG-11 cannot recur.")
    print("      (R1) INITIATOR SIDE -- what the derived obligation set cannot see. The closure is")
    print("      TEXTUAL and scoped to SearchController's out-of-line definitions plus the connect()")
    print("      lines in src/search/SearchController.cpp. STILL EVADABLE, each measured GREEN on a")
    print("      cp -a copy AFTER the v1.9.0 repair: a connect(m_settings, ...) MOVED TO ANOTHER")
    print("      TRANSLATION UNIT (e.g. src/app/AppGraph.cpp); an emit-based chain; a query started")
    print("      through QMetaObject::invokeMethod by string; a SECOND CONTROLLER CLASS; and an")
    print("      initiator defined INLINE IN THE CLASS BODY of SearchController.h, which")
    print("      split_functions() -- an out-of-line-definition parser -- never reads.")
    print("      AND THE CONSEQUENCE IS THE SAME ONE, WHICH IS WHY IT IS SAID HERE AND NOT ONLY ABOUT")
    print("      THE CLOSED FORMS: three of those five hide a SETTINGS-DRIVEN initiation from this")
    print("      parser -- the moved connect, the connect that lives in a second controller class, and")
    print("      the connect that moved into an inline definition in the header -- and every one of")
    print("      them produces the IDENTICAL COLLAPSE the v1.9.0 finding produced: radiusMetres is")
    print("      never derived as a QML-visible initiating write, SettingsPage's own_init goes false,")
    print("      and the page this cycle added a surface to DROPS OUT OF THE OBLIGATION SET ENTIRELY,")
    print("      silently, with this gate green. ONE PRECISION, because it is the only part the parser")
    print("      does catch: moving ALL FIVE connect(m_settings, ...) lines out of the .cpp empties the")
    print("      edge list and IS a FAIL. Moving only the radiusMetresChanged one leaves four edges, so")
    print("      the gate stays green while the initiating property disappears -- the cheap edit, not")
    print("      the thorough one, is the one that evades. The other two forms drop an initiating")
    print("      METHOD out of the closure instead, collapsing whichever surface reached the query")
    print("      only that way.")
    print("      CLOSED at v1.9.0 (G2): the 3-argument connect(m_settings, &AppSettings::XChanged,")
    print("      lambda) form and the this->m_settings spelling, which used to be SILENTLY SKIPPED;")
    print("      any connect() naming m_settings whose arity, receiver, signal or target this parser")
    print("      cannot read is now a FAIL that prints the text it could not read.")
    print("      (R2) QML / TRIGGER SIDE -- absent from the residual stated before v1.9.0 altogether,")
    print("      and NOTHING in this limb is closed. FIRST, WHAT IS NOT A RESIDUAL, because the")
    print("      sentence that stood here was FALSE ABOUT THIS CODE: every .qml under qml/ IS scanned")
    print("      for both capabilities, and both PROPAGATE UP the FR-27 USES graph, so a component")
    print("      that initiates makes every surface instantiating it an initiator. What is true is")
    print("      narrower: a component is never itself a SURFACE, so it bears no obligation of its")
    print("      own, and the propagation only travels along edges the FR-27 parser FORMS -- textual")
    print("      instantiations of type names resolvable to in-repo files. An initiating component")
    print("      reached only through a Loader with a computed source, or through a name that")
    print("      resolves to no in-repo file, carries its capability to nobody.")
    print("      THE REAL ONES, and each initiates a real query while being textually unrecognisable")
    print("      as one: AppSettings.radiusMetres += 500 (compound assignment) is not read as a write;")
    print("      nor is aliasing (var c = ToiletSearch; c.refresh()), nor subscript")
    print("      (ToiletSearch['refresh']()), nor the declarative write")
    print("      Binding { target: AppSettings; property: 'radiusMetres'; value: ... }.")
    print("      (R3) REPORTER SIDE. CLOSED at v1.9.0 by MIT-QML-11(f): credit from a bare occurrence")
    print("      inside a STRING LITERAL (blanked by blank_strings() before the scan), and -- the")
    print("      headline, which was a CONTRADICTION BETWEEN TWO MANDATORY REQUIREMENTS rather than a")
    print("      residual -- credit from the retryPending conjunct AC-13.6a COMPELS in enabled: /")
    print("      visible: / actionEnabled: / actionVisible:. STILL RESIDUAL, because it needs")
    print("      EVALUATION and a textual gate cannot do it: a crediting binding that is DEAD, a")
    print("      Component{}-wrapped or visible: false subtree that is never instantiated or never")
    print("      drawn, and a crediting binding whose runtime string is EMPTY. (f) closes the")
    print("      compelled-companion hole; it does NOT make the predicate semantic. The dead-binding")
    print("      limb is narrower than it looks and is now bounded rather than implied: a reporter")
    print("      read inside a PROPERTY DECLARATION goes through the one-hop resolution whatever the")
    print("      property is called, so QtObject { property string text: ToiletSearch.lastErrorText }")
    print("      is the dead binding it is and not a 'text:' context -- but a dead binding whose name")
    print("      is one this file never reads is still a FAIL, and that is the only thing that makes")
    print("      the class loud. A crediting binding on a LIVE property of an item that is never drawn")
    print("      remains invisible to any textual rule.")
    print("      (R4) THE US-14 / AC-13.48 INDICATOR PINS' REACH -- stated here because it was stated")
    print("      nowhere. The clauses in the US-14 section are GUARD-SCOPED, not identity-scoped and")
    print("      not line-scoped: a tree-wide census derives every text-bearing element whose")
    print("      visibility is bound to centreMode === Manual (directly, through an enclosing block,")
    print("      or through a same-file alias), requires that set to land in exactly AC-13.18a's two")
    print("      files, requires every member to be classified IN THE TREE as indicator or exit, and")
    print("      requires exactly one indicator per surface. About each indicator it then proves four")
    print("      things: its text is one bare qsTr() of at most 24 characters, that literal carries no")
    print("      word ending in -ing, the string appears exactly once in its own file, and the two")
    print("      surfaces agree -- all four taken FROM the member, none from a literal named in here.")
    print("      They prove NOTHING about a string on those surfaces that is bound to NO guard at all")
    print("      (REQUIREMENTS §53.4's stated, priced residual); nothing about what is RENDERED (24")
    print("      source characters is a budget, not a measured width -- only AC-13.3a's device")
    print("      photograph proves fit); nothing about whether the indicator is VISIBLE when the mode")
    print("      is manual (the visible: binding's TEXT is read, its EVALUATION is not); and nothing")
    print("      about whether a wording is GOOD -- the participle rule refuses a lexical class, it")
    print("      does not judge a sentence, and it is deliberately stronger than the criterion it")
    print("      serves. WHETHER AC-13.15a(2) BINDS THE INDICATOR OR THE WHOLE SURFACE IS NO LONGER")
    print("      OPEN: stage 1 RULED it on 2026-09-16 (REQUIREMENTS §53.1-§53.3, AC-13.15c) -- it")
    print("      binds the mode-indicator ROLE, not the surface and NOT an id -- and NG-60 forbids a")
    print("      tree-wide or surface-wide participle scan as the answer, in this cycle or a later")
    print("      one. The sentence that stood here called that question open and defended the")
    print("      id-locator the same ruling rejected; it was the third time this residual was wrong,")
    print("      and AC-13.8a makes its accuracy a criterion.")
    print("      The fail-closed clauses make drift in the PARSER loud, but not drift in the SHAPE.")
sys.exit(1 if findings else 0)
FR32PY
)"

if ! python3 -c "$fr32_py" "$root" "$fr27_edges" "$fr32_exceptions" "$fr33_exceptions"; then
  fail=1
fi


# ======================================================================
# CYCLE 8 -- THE BUG-27 ADDENDUM: FR-46 (the touch floor) and the widened
# Silica-private rule
#
# ARCHITECTURE.md §21.14-§21.23 (change-set rows 26, 27, 28) · ADR-043 ·
# ADR-046 · REQUIREMENTS.md §74 (FR-46, AC-15.34, AC-15.41, AC-15.42) ·
# THREAT_MODEL.md §7.18.12 RULING 11 · NG-67, NG-79, NG-82 · T-Q45
#
# WHY THIS EXISTS. NFR-07 has stated "no touch target below Silica's own
# minimum" since v1.0 and NO GATE, TEST OR CHECKLIST ROW IN THIS REPOSITORY
# HAS EVER CHECKED A TOUCH DIMENSION. 1.6.0 shipped an AttributionLabel whose
# BackgroundItem was sized from text metrics -- ~441 x 48 px, about 9:1, with
# the SHORT axis the one a finger must land on, 38-43 % of Theme.itemSizeSmall
# at default font and below Theme.itemSizeExtraSmall at EVERY font scale --
# while the sysroot's own Sailfish/Silica/BackgroundItem.qml:56 declares
# `implicitHeight: Theme.itemSizeSmall`. The port overrode Silica's own answer
# DOWNWARD, and nothing noticed for six cycles.
#
# WHAT THIS SECTION MEASURES, in one sentence each:
#   FR-46  -- that no block of a Silica type whose implicit size the SYSROOT
#             states binds that axis to something SMALLER than the sysroot's
#             own value. The floors are READ from the sysroot, never written
#             down here.
#   NG-79  -- that no file under qml/ names a Silica-private (_-prefixed)
#             member, in any position, in a binding, or as a shadowing
#             declaration on a Silica type.
#   AC-15.41/NG-82 -- the cycle-8 RE-DERIVATION of the four MapPage.qml
#             clauses and of MIT-QML-12's expectation (row 28), recorded as a
#             re-derivation and not as a reading of a green gate.
#
# WHAT IT DERIVES RATHER THAN HARDCODES:
#   - the per-type, per-axis touch floors, by walking each type's base chain
#     inside $SDK_QML -- the SAME sysroot the FR-27 gate above already reads,
#     so NO NEW INPUT IS INTRODUCED;
#   - the set of types those floors are derived FOR: every Silica type the
#     corpus actually instantiates, taken from this block's own brace walk;
#   - the corpus: every .qml under the tree, its length printed;
#   - the Silica-private NAME SET: every _-prefixed member declared by any
#     .qml under $SDK_QML/Sailfish/Silica, recursively;
#   - the app's own _-prefixed declarations, per file, which is what makes the
#     rule able to tell MapTileGrid's `_tileSize` from Silica's `_showPress`.
#
# WHAT IT REFUSES:
#   - a hand list of types, sites or pixel numbers. FR-46 forbids it in terms
#     and it is the MIT-QML-12 failure mode: a floor written down here goes
#     stale the moment Silica changes one and nothing notices.
#   - a vacuous pass. A corpus of length 0, an empty derived floor set, a
#     floor set that has lost BackgroundItem's height, an empty Silica-private
#     name set, or a declared-here exemption that is never exercised is a FAIL
#     WITH THE NUMBER PRINTED.
#   - reading a _-prefixed Silica member in order to decide anything about
#     this app. The sysroot is read as TEXT to build a name set; no rule here
#     binds, evaluates or depends on a Silica private.
#
# THE ONE ASSERTED INPUT, and why it is not the hand-list failure mode.
# The ORDERING Theme.itemSizeExtraSmall < itemSizeSmall < itemSizeMedium <
# itemSizeLarge < itemSizeExtraLarge cannot be derived: the values live in
# Silica's compiled plugin, not in its QML. It is asserted as five unit NAMES
# whose order is fixed by their own names, and it is guarded for completeness
# IN BOTH DIRECTIONS -- a Theme.itemSize* identifier that appears in a derived
# floor, or in a binding this rule checks, and is not in the ordering is a
# FAIL, not a ranking. MIT-QML-12's failure mode is a hand list of SITES,
# which rots as the instantiation graph moves; this is a list of UNITS, which
# moves only if Silica renames a Theme constant -- and then it fails loudly.
# NOTE FOR WHOEVER SEES THAT FAILURE FIRST: the installed sysroot also uses
# Theme.itemSizeHuge (5 sites, none of them a size declaration on a type this
# corpus instantiates). It is DELIBERATELY absent from the ordering above; the
# day it becomes a derived floor or lands in a checked binding this rule stops
# and asks a human to place it, which is the whole point.
#
# WHAT THIS SECTION DOES NOT DISCHARGE (ADR-046 "Consequences", verbatim in
# substance, because a rule whose reach is not stated will be read as covering
# everything):
#   - IT IS A SOURCE SHAPE, NOT A GEOMETRY EVALUATION. No QML is loaded into
#     an engine here (OQ-46: no gate or test in this repository ever has).
#     `Math.max(Theme.itemSizeSmall, x)` where x is negative still passes, as
#     does an item a parent clips to nothing. AC-15.44's counted device taps
#     are the measurement; this is the normal form, and a normal form is not
#     a measurement. THE NORMAL FORM WAS TIGHTENED and the scope of that is
#     stated exactly: the Math.max limb now has to SPAN the whole expression
#     it is judging, which closes the ARITHMETIC WRAPPER
#     (`Math.max(Theme.itemSizeSmall, x) * 0.3`, `/ 4`, and a Math.max nested
#     inside a Math.min -- all three were shown passing before and convicted
#     after). It does NOT close the ARGUMENT, because nothing here evaluates
#     x. A whole-expression shape is a stronger shape and still not a reading.
#   - THE ORDERING IS AN ASSERTION ABOUT THE DEVICE. If the target's Theme
#     values do not follow the reference ordering the ranking is wrong.
#     MANUAL_QA_CHECKLIST §5.3's Screen.width/Screen.height/pixel-ratio
#     reading -- owed since cycle 3 and never returned -- is what would
#     convert it into a reading.
#   - IT JUDGES DECLARED DIMENSIONS ON SILICA BLOCKS ONLY. A size bound on an
#     APP component that happens to wrap a Silica type (`AttributionLabel {
#     height: ... }` in a page) is invisible to it; the floor lives with the
#     Silica block inside the component's own file, which is where this rule
#     finds it.
#   - IT SAYS NOTHING ABOUT WIDTH-AXIS REACHABILITY. ADR-043's split is on
#     the HEIGHT AXIS ONLY (L4-paint and L4-input share their bottom edge,
#     their left edge and their width), so no width-based rule in this tree
#     had to move and none did.
#
# NG-67: BOTH RULES WERE SHOWN FAILING BEFORE THEY WERE ACCEPTED, and the
# corpus this block reads can be pointed at any tree with BUG27_TREE=<dir> for
# exactly that purpose. The override MOVES the corpus; it cannot disable the
# rule (a tree with zero .qml files is a FAIL, existence first), and it is
# unset in every CI and release path. FR-46 was run against the extracted,
# shipped 1.6.0 tree and convicted qml/components/AttributionLabel.qml:20 and
# qml/pages/AboutPage.qml:208 AND NOTHING ELSE; the widened _-rule was run
# against a synthetic tree carrying `_screenMargin: 0` inside
# AttributionLabel.qml -- the exact evasion §74.6 found passing every gate in
# this repository -- and convicted it on two independent limbs.
echo "== FR-46 / ADR-046 the touch floor is READ from Silica (BUG-27, AC-15.34) =="
echo "== NG-79 / AC-15.42 the Silica-private rule, derived and tree-wide (T-Q45) =="

bug27_tree="${BUG27_TREE:-$qml}"
if [ "$bug27_tree" != "$qml" ]; then
  echo "note: BUG-27 corpus OVERRIDDEN to $bug27_tree (NG-67 demonstration mode; this is not a CI path)"
fi

bug27_py="$(cat <<'BUG27PY'
import os, re, sys

root    = sys.argv[1]
sdk_qml = sys.argv[2]
tree    = sys.argv[3]

findings = []
def fail(msg):
    findings.append(msg)

def relc(p):
    # Display paths as qml/<...> whatever tree the corpus was pointed at, so a
    # demonstration run against another tree prints the same locators the
    # architecture records.
    return os.path.relpath(p, os.path.dirname(os.path.normpath(tree)))

def emit_and_exit():
    for m in findings:
        print("FAIL: " + m)
    sys.exit(1 if findings else 0)

def read(p):
    try:
        with open(p, "r", errors="replace") as fh:
            return fh.read()
    except Exception as e:
        fail("BUG-27: cannot read %s (%s) -- a file this block cannot read is a FAIL, never a skip" % (p, e))
        return ""

# ---- THIS BLOCK'S OWN STRIPPERS, and its own invariance ------------------
#
# MIT-QML-13(b1). blank_comments()/blank_strings() are copied from the FR-27
# block deliberately and not shared: each python block in this script states
# its own invariance over its OWN corpus rather than referring to another's.
# THIS block's corpus is the .qml tree + every .qml under
# $SDK_QML/Sailfish/Silica + the (b2) fixture -- which is NOT the FR-27
# block's (qml + src/app/AppGraph.cpp + the fixture) and NOT the shell half's
# (qml + src/search/SearchController.cpp + the fixture). The claim is
# BYTE-OFFSET preservation, not merely line preservation, because every line
# number this block prints is counted in the TRANSFORMED text: a
# transformation that shortened the text would move every offset after it and
# every locator printed below would be wrong in silence.
PY_SHAPES = ("STATE-OUTSIDE", "STATE-STRING-DOUBLE", "STATE-STRING-SINGLE",
             "STATE-LINE-COMMENT", "STATE-BLOCK-COMMENT",
             "EDGE-STRING-ESCAPE", "EDGE-STRING-CLOSED",
             "EDGE-STRING-SPANS-LINES", "EDGE-STRING-UNTERMINATED-AT-EOF",
             "EDGE-COMMENT-EXOTIC-TERMINATOR",
             "EDGE-COMMENT-MARKER-INSIDE-STRING",
             "EDGE-BLOCK-SPANS-LINES", "EDGE-BLOCK-UNTERMINATED",
             "STATE-REGEX-LITERAL", "STATE-TEMPLATE-LITERAL",
             "EDGE-REGEX-CHAR-CLASS", "EDGE-REGEX-NEWLINE-ABORTED",
             # cycle-9 RE-REVIEW, H1. The regex-vs-division decision is now
             # a set of NAMED BRANCHES and each of them is a transition, so
             # each is counted and each must have a fixture case. The two
             # DIVISION names are here for the same reason the REGEX ones
             # are: H1 was open in BOTH directions, and a census that only
             # watches the reading it got wrong last time is the same
             # enumerated-list defect one cycle later.
             "EDGE-REGEX-AFTER-CONTROL-PAREN",
             "EDGE-DIVISION-AFTER-CALL-PAREN",
             "EDGE-DIVISION-AFTER-INCREMENT",
             "EDGE-TEMPLATE-INTERPOLATION",
             "EDGE-TEMPLATE-UNTERMINATED")

# ---- ECMAScript LITERAL FORMS THAT ARE NEITHER CODE NOR COMMENT ---------
#
# MIT-QML-13(b1), cycle 9, T-Q32/T-Q33 class. Two literal forms below are
# copied VERBATIM rather than blanked, and the direction is deliberate: every
# caller of these two functions is a PROHIBITION rule, so leaving text visible
# errs CLOSED (a token that is really there is still read) while blanking it
# errs OPEN. A '/' that is really a division and is misread as a regex
# therefore costs a few characters that are not blanked; the converse mistake
# -- the one this script shipped until cycle 9 -- hid whole lines:
#   `s.replace(/[//]/g, "") ; root.preventStealing = true`
# read the '//' inside the character class as a line comment and blanked the
# assignment after it. The same defect ran in the DERIVATION direction as
# well, one character wide: a regex holding a quote (`/"/g`) opened string
# state and swallowed the rest of the line of a SYSROOT file, which can move a
# handler in or out of limb (vi)'s reacting set.
RX_KW = frozenset(("return", "typeof", "instanceof", "in", "new",
                   "delete", "void", "throw", "case", "do", "else",
                   "yield", "await"))

# `of` IS NOT IN THAT SET, and its absence is deliberate. Every other word
# above is a RESERVED word and cannot be an identifier; `of` is CONTEXTUAL,
# so `var of = 4; var q = of / 2, s = "a/b"` is legal code in which the '/'
# is a DIVISION -- and reading it as a regex swallowed the quote and blanked
# the rest of the line (cycle-9 adversarial pass). The only place `of` is an
# operator is a for-of head, where the regex position is after the ')' and is
# decided by the paren rule below.

# THE WORDS THAT MAKE A `( ... )` GROUP A CONTROL-FLOW HEAD rather than a
# call or a parenthesised expression. This set is the whole content of the
# cycle-9 RE-REVIEW's H1: the previous form returned "division" for EVERY
# ')', and `if (t) /[//]/.test(t)` is a REGEX, so scan_regex was never
# called, the '//' inside the character class was read as a line comment,
# and `root.preventStealing = true` after it was blanked -- limb (vi)
# counted 0 on a REAL SHIPPED FILE and the gate exited 0. ECMAScript settles
# this by looking at what the MATCHING '(' belongs to, which is what the
# paren stack below carries.
RX_PAREN_KW = frozenset(("if", "for", "while", "with", "switch", "catch"))

# THE FOUR ECMAScript LINE TERMINATORS. A '//' comment ends at EVERY one of
# them and a regex literal may cross NONE of them. A scanner that knows only
# LF blanks code the engine EXECUTES: `var a = 1 // c<U+2028>root.preventStealing
# = true` runs the assignment, and both scanners in this project hid it until
# the cycle-9 adversarial pass. Verified against the engine, not assumed --
# qmllint ends the comment at CR, LS and PS and parses what follows as code.
LINE_TERM = "\n\r\u2028\u2029"   # LF, CR, LINE SEPARATOR, PARAGRAPH SEPARATOR
# THE \r LIMB IS UNREACHABLE HERE AND IS KEPT AS A GUARD, NOT AS A CLAIM.
# Cycle-9 re-review #2, a Low, and it is worth the four lines because the
# sentence it corrects -- "all four ECMAScript line terminators" -- is the
# kind that stops a reader checking. read() opens in TEXT MODE, so python
# universal-newline translation has already turned every CR and CRLF into a
# LF before this set is consulted; no character in `src` is ever "\r". The
# BEHAVIOUR is nonetheless correct, and correct for that same reason rather
# than by accident of this set: the translation maps a CR onto the LF this
# scanner does handle, so a comment the engine ends at a CR is ended here
# too. The limb stays so that opening in binary or with newline="" cannot
# silently make the file WRONG, and this note stays so that nobody reads it
# as evidence that the CR path is exercised -- it is not, by any corpus.
# The sibling awk scanner in tools/check-security-gates.sh reads RECORDS at
# "\n" and therefore DOES see a CR inside $0; its limb is live. The two
# claims are different and must not be quoted as one.
WS = " \t" + LINE_TERM

# The marker left in prev_ch by a COMPLETED VALUE -- a string, a regex or a
# template literal. It is deliberately NOT ')': ')' now consults the paren
# stack, and a value is not a parenthesis. `"a" / 2` is a division and
# `f(a) / 2` is a division, but they are division for DIFFERENT REASONS and
# spelling them the same character is how the stack would be read stale.
VALUE_END = "\x00"


# ---- THE RESIDUAL OF THIS SCANNER, MEASURED AND NAMED --------------------
#
# Stated here rather than left to be discovered, because an unmeasured premise
# about a stripper is what cost this project H1, then H2, then three more
# fail-opens in an adversarial pass.
#
# (r1) THE '}' BRANCH IS A CONVENTION, NOT A DERIVATION. Distinguishing a
#      block-closing '}' from an object-literal-closing one needs a parser.
#      The convention (block, so a regex may start) is what every ECMAScript
#      lexer uses. The shape it gets wrong is `var o = {a:1} / 2, s = "x/y"`
#      -- arithmetic on an object literal, which is not valid arithmetic --
#      and there the misread regex swallows one quote. Zero instances in any
#      corpus this gate reads.
#
# (r2) WHAT USED TO STAND HERE WAS FALSE AND IS STRUCK. It read: "a string
#      literal that does not close on its line is terminated at the newline,
#      so the lines after it are read as CODE ... THE DIRECTION IS CLOSED --
#      shader text is read as code, so a rule can only ever match MORE, never
#      less." IT IS FAIL-OPEN. QML accepts a multi-line string literal; when
#      the body a newline-terminated reading re-exposes as "code" contains an
#      unterminated `/*`, comment state opens on text that is really string
#      content and the comment then swallows the REAL code after the literal
#      closes -- straight through a prohibited token, on a file qmllint
#      accepts. Both gates exited 0 on an injected `new XMLHttpRequest()`.
#      The reading is now the engine's: a string literal MAY span lines, and
#      a quote that closes NOWHERE in the file is not a literal at all (that
#      is a typo, and letting it run to end of file would blind everything
#      after it). Both directions are counted -- EDGE-STRING-SPANS-LINES and
#      EDGE-STRING-UNTERMINATED-AT-EOF -- so neither is a premise again.


def rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
    """True when a '/' here OPENS a regex literal rather than being the
    division operator. Decided from the last significant token, which is the
    only thing that distinguishes them in ECMAScript.

    EVERY BRANCH IS NAMED, because both error directions are fail-OPEN and
    the cycle-9 re-review demonstrated both:
      - a regex misread as a division lets the '//' inside `/[//]/` open
        line-comment state and blanks the rest of the line (H1, direction A);
      - a division misread as a regex swallows an odd number of quotes,
        inverts string parity, and blank_strings then blanks the rest of the
        line (H1, direction B). "Literals are copied verbatim, so a misread
        division leaves text visible" was the claim this refutes: the text of
        the LITERAL is visible, the text AFTER it is not.
    """
    if prev_ch is None:
        return True                       # start of file: a value may start
    if prev_ch == VALUE_END:
        return False                      # `"a" / 2`, `/re/ / 2`
    if prev_ch == ')':
        # `if (t) /re/` REGEX; `f(a) / 2` DIVISION. paren_word is the word
        # that was in front of the '(' this ')' closed. When there is NO such
        # record -- the stack underflowed -- the answer is UNKNOWN, and an
        # unknown must not license blanking: read it as a regex, which is
        # copied verbatim and hides nothing.
        return paren_word is None or paren_word in RX_PAREN_KW
    if prev_ch == ']':
        return False                      # `a[0] / 2`, `[1,2] / 2`
    if prev_ch == '}':
        # A '}' ends a BLOCK far more often than an object literal, and a
        # statement may begin with a regex. This is the one branch that is a
        # convention rather than a derivation; see (r1) above.
        return True
    if prev_ch in "+-" and doubled:
        return False                      # `i++ / 2`, `i-- / 2`
    if prev_ch.isalnum() or prev_ch in "_$":
        # A WORD REACHED THROUGH '.' IS A PROPERTY NAME, NEVER AN OPERATOR.
        # `o.in / 2`, `o.return / 2`, `o.new / 2` are divisions on a member;
        # without this clause the keyword set claimed them and blank_strings
        # blanked the rest of the line (cycle-9 adversarial pass).
        return (not after_dot) and prev_word in RX_KW
    return True                           # after an operator or a separator


def scan_regex(src, i):
    """src[i] is '/'. -> (index past the literal AND its flags, whether a '/'
    appeared inside a [...] class), or (None, False) when it does not close on
    its own line. A regex literal cannot cross a LINE TERMINATOR -- any of the
    four -- so the terminator is the ABORT condition and the '/' is re-read as
    an ordinary character: a misread division can never run away to end of
    file."""
    j, n = i + 1, len(src)
    cls = cls_slash = False
    while j < n:
        ch = src[j]
        if ch in LINE_TERM:
            return (None, False)
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if cls:
            if ch == '/':
                cls_slash = True
            elif ch == ']':
                cls = False
            j += 1
            continue
        if ch == '[':
            cls = True
            j += 1
            continue
        if ch == '/':
            j += 1
            while j < n and src[j].isalpha():
                j += 1
            return (j, cls_slash)
        j += 1
    return (None, False)


def scan_string(src, i):
    """src[i] opens a string literal. -> the index PAST the closing quote, or
    None when that quote closes NOWHERE in the file.

    IT MAY CROSS LINE TERMINATORS, because QML's engine accepts that and
    Silica's own GLSL `vertexShader: "..."` blocks are written that way. See
    (r2) above for what the newline-terminated reading cost."""
    q = src[i]
    n = len(src)
    j = i + 1
    while j < n:
        if src[j] == '\\' and j + 1 < n:
            j += 2
            continue
        if src[j] == q:
            return j + 1
        j += 1
    return None


def scan_template(src, i, b=None):
    """src[i] is '`'. -> the index PAST the closing backtick, or len(src)
    when the literal is never closed.

    `${ ... }` IS AN INTERPOLATED EXPRESSION, NOT LITERAL TEXT: its braces
    are matched, and a quote, a '//' or a nested template inside one does not
    end the literal. Taking the first backtick after the opener as the closer
    -- what this scanner did until the cycle-9 re-review -- ends the literal
    in the MIDDLE of `a${ f("`") }b`, leaves a stray quote behind it, and
    blank_strings blanks the rest of the line, token and all.

    An unclosed template runs to end of file, and THAT direction is safe:
    template text is copied VERBATIM, so it hides nothing from a prohibition
    rule. What it loses is the states after it, so it is COUNTED as
    EDGE-TEMPLATE-UNTERMINATED rather than assumed not to happen."""
    n = len(src)
    j = i + 1
    while j < n:
        ch = src[j]
        if ch == '\\' and j + 1 < n:
            j += 2
            continue
        if ch == '`':
            return j + 1
        if ch == '$' and j + 1 < n and src[j + 1] == '{':
            if b is not None:
                b("EDGE-TEMPLATE-INTERPOLATION")
            j += 2
            depth = 1
            while j < n and depth > 0:
                d = src[j]
                if d == '\\' and j + 1 < n:
                    j += 2
                    continue
                if d == '"' or d == "'":
                    q = d
                    j += 1
                    while j < n:
                        if src[j] == '\\' and j + 1 < n:
                            j += 2
                            continue
                        if src[j] == q:
                            j += 1
                            break
                        j += 1
                    continue
                if d == '`':
                    j = scan_template(src, j, b)
                    continue
                if d == '{':
                    depth += 1
                elif d == '}':
                    depth -= 1
                j += 1
            continue
        j += 1
    if b is not None:
        b("EDGE-TEMPLATE-UNTERMINATED")
    return n


def _es_strip(src, do_comments, do_strings, cnt=None):
    """THE ONE ECMAScript SCANNER, in two blanking modes.

    do_comments  comment text -> spaces, STRING LITERALS INTACT
    do_strings   string CONTENT -> spaces, quotes kept, comments not touched

    ONE LOOP, NOT TWO. Until cycle 9 blank_comments() and blank_strings() each
    carried their own copy of the regex/template/paren decision, and a
    decision held in two places is a decision that disagrees with itself the
    first time one copy is edited. The two exported names below are thin
    wrappers; there is one implementation.

    REGEX and TEMPLATE literals are copied VERBATIM in both modes and read as
    neither code nor comment, so a quote or a '//' inside one changes no
    state. Pass a dict as `cnt` and the SAME SINGLE LOOP reports how many
    times each state was entered and each transition taken; a census written
    as a second loop is a second thing to keep in step, which is the defect
    MIT-QML-13 exists to retire.

    LENGTH- AND LINE-PRESERVING BY CONSTRUCTION, including across a
    multi-line string: a blanked character becomes a space UNLESS it is a
    line terminator, which is emitted unchanged."""
    def b(k):
        if cnt is not None:
            cnt[k] = cnt.get(k, 0) + 1
    out = []
    i, n = 0, len(src)
    prev_ch, prev_word, gap, after_dot = None, "", False, False
    parens, paren_word, doubled = [], None, False
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            end = scan_string(src, i)
            if end is not None:
                q = c
                b("STATE-STRING-DOUBLE" if q == '"' else "STATE-STRING-SINGLE")
                # UNITS: ONE PER LITERAL. This bumps once for a literal whose
                # text contains a terminator, however many lines it crosses.
                # The awk scanner counts the SAME NAME ONCE PER LINE on which a
                # literal is still open, so 4 there is 2 here and neither is
                # wrong. Cycle-9 re-review #2 recorded that this mismatch was
                # "stated NOWHERE", confirmed by three reviewers independently;
                # it is stated here, at the other bump site, and MEASURED on
                # every run against tools/fixtures/es_scanner_divergence.expected.
                if any(ch in LINE_TERM for ch in src[i:end]):
                    b("EDGE-STRING-SPANS-LINES")
                out.append(q)
                k = i + 1
                while k < end - 1:
                    ch = src[k]
                    if ch == '\\' and k + 1 < end - 1:
                        b("EDGE-STRING-ESCAPE")
                        if do_strings:
                            # A LINE TERMINATOR SURVIVES ITS OWN ESCAPE. `\\`
                            # before a newline is a LineContinuation (and, in
                            # C++, a phase-2 splice); blanking BOTH characters
                            # deletes the newline and this function stops being
                            # line-preserving -- every line number taken out of
                            # the transformed text then shifts. Measured on
                            # tools/fixtures/strip_c.fixture: 89 lines in, 87
                            # out, and it went unseen because that fixture is
                            # in the SHELL scanner corpus and not this one.
                            out.append(' ')
                            out.append(src[k + 1] if src[k + 1] in LINE_TERM else ' ')
                        else:
                            out.append(src[k]); out.append(src[k + 1])
                        k += 2
                        continue
                    if src[k:k + 2] == '//' or src[k:k + 2] == '/*':
                        b("EDGE-COMMENT-MARKER-INSIDE-STRING")
                    if do_strings and ch not in LINE_TERM:
                        out.append(' ')
                    else:
                        out.append(ch)
                    k += 1
                out.append(src[end - 1])
                b("EDGE-STRING-CLOSED")
                i = end
                prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                continue
            # A quote that closes NOWHERE is a typo, not a literal. Emit it as
            # an ordinary character and keep scanning: blanking to end of file
            # on a typo is how a stripper blinds a whole file.
            b("EDGE-STRING-UNTERMINATED-AT-EOF")
        if c == '`':
            b("STATE-TEMPLATE-LITERAL")
            j = scan_template(src, i, b)
            out.append(src[i:j]); i = j
            prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '/':
            b("STATE-LINE-COMMENT")
            j = i
            while j < n and src[j] not in LINE_TERM:
                j += 1
            if j < n and src[j] != '\n':
                b("EDGE-COMMENT-EXOTIC-TERMINATOR")
            out.append(' ' * (j - i)); i = j
            continue
        if do_comments and c == '/' and i + 1 < n and src[i + 1] == '*':
            b("STATE-BLOCK-COMMENT")
            out.append(' '); out.append(' '); i += 2
            spans = False
            while i < n and not (src[i] == '*' and i + 1 < n and src[i + 1] == '/'):
                if src[i] in LINE_TERM:
                    spans = True
                out.append(src[i] if src[i] in LINE_TERM else ' '); i += 1
            if spans:
                b("EDGE-BLOCK-SPANS-LINES")
            if i < n:
                out.append(' '); out.append(' '); i += 2
            else:
                b("EDGE-BLOCK-UNTERMINATED")
            continue
        if c == '/':
            if rx_can_start(prev_ch, prev_word, paren_word, doubled, after_dot):
                j, cls_slash = scan_regex(src, i)
                if j is not None:
                    b("STATE-REGEX-LITERAL")
                    if prev_ch == ')':
                        b("EDGE-REGEX-AFTER-CONTROL-PAREN")
                    if cls_slash:
                        b("EDGE-REGEX-CHAR-CLASS")
                    out.append(src[i:j]); i = j
                    prev_ch, prev_word, gap, after_dot = VALUE_END, "", False, False
                    continue
                b("EDGE-REGEX-NEWLINE-ABORTED")
            elif prev_ch == ')':
                b("EDGE-DIVISION-AFTER-CALL-PAREN")
            elif prev_ch in "+-" and doubled:
                b("EDGE-DIVISION-AFTER-INCREMENT")
        if c not in WS:
            b("STATE-OUTSIDE")
            if c.isalnum() or c in "_$":
                if gap or not prev_word:
                    prev_word = c
                    after_dot = (prev_ch == '.')
                else:
                    prev_word = prev_word + c
                doubled = False
            else:
                if c == '(':
                    parens.append(prev_word)
                elif c == ')':
                    paren_word = parens.pop() if parens else None
                doubled = (c in "+-" and prev_ch == c)
                prev_word = ""
                after_dot = False
            prev_ch = c
            gap = False
        else:
            # A WORD ENDS AT WHITESPACE. Without this the accumulator ran
            # every word since the last punctuation together, so
            # `else return /re/` produced prev_word == "elsereturn", which is
            # in no keyword set and read the regex as a division -- the
            # second trigger of the cycle-9 re-review's H1.
            gap = True
        out.append(c); i += 1
    return "".join(out)


def blank_comments(src, cnt=None):
    """Comments -> spaces, line terminators preserved, STRING LITERALS INTACT."""
    return _es_strip(src, True, False, cnt)


def blank_strings(src):
    """String CONTENT -> spaces (quotes and line terminators kept). Runs on
    blank_comments() output, where regex and template literals survive."""
    return _es_strip(src, False, True)

# ---- EXISTENCE FIRST: the sysroot ---------------------------------------
sil_root = os.path.join(sdk_qml, "Sailfish", "Silica")
if not os.path.isdir(sil_root):
    fail("FR-46/ADR-046: %s does not exist, so no touch floor can be DERIVED and FR-46 would be\n"
         "      asserted against nothing. This block FAILS on absence exactly as the FR-27 gate above\n"
         "      does, and for the same reason (ARCHITECTURE 18.2.1). Override with\n"
         "      SDK_QML=<path to .../usr/lib64/qt5/qml>." % sil_root)
    emit_and_exit()

sys_files = []
for dp, dn, fn in os.walk(sil_root):
    for f in sorted(fn):
        if f.endswith(".qml"):
            sys_files.append(os.path.join(dp, f))
sys_files.sort()
if not sys_files:
    fail("FR-46/ADR-046: zero .qml files under %s. A floor derivation over an empty sysroot would\n"
         "      turn every type unconstrained and pass silently -- which is the vacuous pass this\n"
         "      derivation exists to prevent." % sil_root)
    emit_and_exit()

# type name -> defining file. The top-level Sailfish/Silica/ definition wins
# over private/ and Background/ when a name appears in both.
sysmap = {}
for p in sys_files:
    t = os.path.basename(p)[:-4]
    if t not in sysmap or os.path.dirname(p) == sil_root:
        sysmap[t] = p

# ---- EXISTENCE FIRST: the corpus ----------------------------------------
if not os.path.isdir(tree):
    fail("FR-46/ADR-046: the corpus root %s does not exist -- a gate that passes when it can see\n"
         "      nothing is the exact failure AC-12.5a(4) was written against." % tree)
    emit_and_exit()
#
# THREE CORPORA, DERIVED FROM ONE WALK, AND THE REASON THERE ARE THREE.
# Cycle-9 review, H1: the properties below are STATED over `qml/` and were
# ENFORCED over `*.qml`, and there is no compensating control for the gap --
# `sailfishapp.prf:41` is `qml.files = qml`, which deploys the DIRECTORY
# WHOLESALE, so a `.js` beside the `.qml` files ships with no `.pro` edit at
# all. The falsifier that closed the argument was `qml/components/grab.js`
# holding `item.preventStealing = true`, imported and called: exit 0.
#   corpus      -- the .qml files. Everything that needs QML OBJECT STRUCTURE
#                  (the floor table, the WALK, limb (iii)) reads this and only
#                  this, because a .js has no root block to have a level 1.
#   js_corpus   -- the .js files. The QML engine EXECUTES these, and limbs
#                  (i), (ii), (iv) and (vi) are per-line bars over
#                  comment-blanked text, which is a LEXICAL reading that JS
#                  and QML share exactly -- same comment syntax, same string
#                  syntax, and since this cycle the same regex and template
#                  literal handling. Nothing about those four limbs needed the
#                  QML half of the grammar, which is why widening them is a
#                  corpus change and not a new parser.
#   ship_other  -- every OTHER file under the directory that ships. Read RAW,
#                  because there is no comment syntax that may be ASSUMED for
#                  an unknown extension and assuming one is how text gets
#                  hidden from a prohibition rule. Only limb (vi)'s flat token
#                  bar reads it; a literal reacting-token spelling in a shipped
#                  file is worth a FAIL whatever the file claims to be.
# ALL THREE ARE DERIVED FROM THE SAME WALK, so their UNION is exactly "what
# os.walk() REACHES under qml/", and the three lengths are printed.
#
# THAT IS NARROWER THAN "THE DEPLOYED SET", AND THE SENTENCE THAT SAID
# OTHERWISE IS STRUCK (cycle-9 re-review, LOW). It read "their UNION is
# exactly what ships under qml/ BY CONSTRUCTION". os.walk() defaults to
# followlinks=False, so a SYMLINKED SUBDIRECTORY under qml/ is reached by
# none of the three lists -- and whether qmake's `qml.files = qml` actually
# follows such a link on deploy is UNVERIFIED here, so the honest move is
# neither to claim it does nor to claim it does not.
#
# TWO THINGS ARE DONE ABOUT IT AND BOTH ARE STATED: the claim above is
# narrowed to what the walk can support, AND a symlinked directory under the
# tree is now a FAIL BY NAME rather than a silent omission -- if one ever
# appears, the person who added it can say what qmake does with it, which is
# the one thing this script cannot find out on its own. Measured on this
# tree: zero. Symlinked FILES are still walked normally; only directories are
# the blind spot, because only directories are descended into.
#
# WHAT IS *NOT* WIDENED, NAMED HERE SO IT IS NOT DISCOVERED AT REVIEW:
#   - THE FR-27 BLOCK and THE FR-32 BLOCK above keep their own `*.qml`
#     corpora. Their subjects are the QML OBJECT GRAPH -- import resolvability
#     of instantiated TYPES, and which SURFACE reads which outcome property --
#     and a .js has neither an instantiation nor a surface. This is a
#     different claim from H1's: there the property was lexical and the corpus
#     was narrower than the property, which is a gap; here the property is
#     structural and the corpus matches it.
#   - `authored_files()` in check-security-gates.sh, whose 126 is a count of
#     authored source under src/ and tests/ and is quoted in four documents.
#     `qml_files()` in that same script IS widened, one line, for exactly H1's
#     reason -- MIT-IPC-01 counts Qt.openUrlExternally "in qml/".
corpus, js_corpus, ship_other, sym_dirs = [], [], [], []
for dp, dn, fn in os.walk(tree):
    for d in sorted(dn):
        if os.path.islink(os.path.join(dp, d)):
            sym_dirs.append(os.path.join(dp, d))
    for f in sorted(fn):
        q = os.path.join(dp, f)
        if f.endswith(".qml"):
            corpus.append(q)
        elif f.endswith(".js"):
            js_corpus.append(q)
        else:
            ship_other.append(q)
corpus.sort(); js_corpus.sort(); ship_other.sort()
if sym_dirs:
    fail("FR-46/ADR-046: %d SYMLINKED DIRECTOR(Y/IES) under %s. os.walk() does not descend into one\n"
         "      (followlinks=False), so every file below it is invisible to all three corpora below --\n"
         "      and whether qmake's `qml.files = qml` FOLLOWS such a link when it deploys the directory\n"
         "      wholesale is not something this script can find out. Failing by name rather than\n"
         "      omitting silently: state what the link is for and what the deploy does with it.\n"
         "      %s" % (len(sym_dirs), relc(tree), "\n      ".join(relc(q) for q in sym_dirs)))
    emit_and_exit()
# The .qml and .js files, in one list, in the order the limbs report them.
exec_corpus = sorted(corpus + js_corpus)
if not corpus:
    fail("FR-46/ADR-046: zero .qml files under %s. THE CORPUS IS DERIVED (a glob, its length printed),\n"
         "      and a derived corpus of length 0 is a FAIL, never a silent pass (RULING 11 C2)." % tree)
    emit_and_exit()

fixture_qml = os.path.join(root, "tools", "fixtures", "strip_comments.fixture")
# MIT-QML-13(b1)(b2), cycle 9: the ECMAScript-literal half of this scanner's
# shape list. A SECOND file because strip_comments.fixture is one half of a
# BYTE-FOR-BYTE pinned pair for the SHELL scanner, which implements none of
# these states; putting the cases there would move pinned bytes without
# changing anything the shell scanner does. Read by the python (b1) loops and
# -- since the cycle-9 re-review's M4 -- by the (b2) OUTPUT ORACLE in the
# FR-27 block, which pins both stripper outputs AND the census counts against
# strip_js.fixture.expected. No RULE scans it.
fixture_js = os.path.join(root, "tools", "fixtures", "strip_js.fixture")
# THE SECOND ECMAScript FIXTURE, and the reason there are two is mechanical:
# a "runs to END OF FILE" case ENDS ITS FILE. strip_js.fixture ends with an
# unterminated TEMPLATE literal, which consumes everything after it, so the
# unterminated STRING case cannot also live there -- whichever came second
# would sit inside the first and never be reached. Two to-EOF states, two
# files, both in every corpus and both pinned.
fixture_js_eof = os.path.join(root, "tools", "fixtures", "strip_js_eof.fixture")

# ---- MIT-QML-13(b1): this block's invariance, over this block's corpus ---
b1_n = 0
b1_cnt = dict.fromkeys(PY_SHAPES, 0)
b1_corpus = (corpus + js_corpus + sys_files
             + [f for f in (fixture_qml, fixture_js, fixture_js_eof) if os.path.isfile(f)])
for b1_f in b1_corpus:
    b1_raw = read(b1_f)
    b1_bc = blank_comments(b1_raw, b1_cnt)
    b1_bs = blank_strings(b1_bc)
    if len(b1_bc) != len(b1_raw) or b1_bc.count("\n") != b1_raw.count("\n"):
        fail("MIT-QML-13(b1)/BUG-27: blank_comments() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out). Every locator this block prints is an OFFSET counted "
             "in the transformed text." % (b1_f, len(b1_raw), b1_raw.count("\n"), len(b1_bc), b1_bc.count("\n")))
    if len(b1_bs) != len(b1_bc) or b1_bs.count("\n") != b1_bc.count("\n"):
        fail("MIT-QML-13(b1)/BUG-27: blank_strings() is not length- and line-preserving on %s "
             "(%d bytes/%d lines in, %d/%d out)." % (b1_f, len(b1_bc), b1_bc.count("\n"), len(b1_bs), b1_bs.count("\n")))
    b1_n += 1
b1_undeclared = sorted(set(b1_cnt) - set(PY_SHAPES))
if b1_undeclared:
    fail("MIT-QML-13(b1)/BUG-27: blank_comments() counted state(s) PY_SHAPES does not declare: %s."
         % ", ".join(b1_undeclared))
b1_zero = sorted(k for k in PY_SHAPES if b1_cnt.get(k, 0) == 0)
if b1_zero:
    fail("MIT-QML-13(b1)/BUG-27: this block's corpus (%d file(s): the .qml tree + %d sysroot Silica file(s)\n"
         "      + the (b2) fixture) contains NO INSTANCE of: %s. The invariance held over a corpus that\n"
         "      cannot exhibit its own failure, which is not a measurement (THREAT_MODEL v1.9.3 §7.12.1)."
         % (b1_n, len(sys_files), ", ".join(b1_zero)))
if findings:
    emit_and_exit()

# ======================================================================
# PART 1 -- THE FLOOR IS DERIVED, PER TYPE AND PER AXIS (ADR-046)
# ======================================================================
#
# For each type, walk its base-type chain INSIDE THE SYSROOT and take the
# NEAREST (most-derived) declaration of implicitHeight/height/implicitWidth/
# width/contentHeight:
#   - a bare Theme.itemSize*                       -> that unit is the floor
#   - a conditional between bare Theme.itemSize*   -> the SMALLER (conservative)
#   - anything computed                            -> NO derivable floor on that
#     axis, and the type is PRINTED AS UNCONSTRAINED rather than silently
#     skipped.
# `height: implicitHeight` (Button.qml:68) is an ALIAS and is followed to the
# sibling declaration in the same file; that is how Button's floor comes back
# as itemSizeExtraSmall from :69 and not as "computed" from :68.
# Only declarations at the ROOT BLOCK's own level count, which is what keeps
# ListItem.qml:87's `contentHeight: 0` -- inside a PropertyChanges inside a
# State inside an Item -- out of the derivation.
ORDER = ("itemSizeExtraSmall", "itemSizeSmall", "itemSizeMedium",
         "itemSizeLarge", "itemSizeExtraLarge")
AXES = {"height": ("height", "implicitHeight"),
        "width": ("width", "implicitWidth"),
        "contentHeight": ("contentHeight",)}
PROPS = set(p for v in AXES.values() for p in v)
UNIT_RE = re.compile(r'^Theme\.(itemSize[A-Za-z]+)$')
COND_RE = re.compile(r'\?\s*Theme\.(itemSize[A-Za-z]+)\s*:\s*Theme\.(itemSize[A-Za-z]+)\s*$')
ANYUNIT_RE = re.compile(r'Theme\.(itemSize[A-Za-z]+)')

def rank(u):
    return ORDER.index(u) if u in ORDER else None

def smaller(a, b):
    ra, rb = rank(a), rank(b)
    if ra is None:
        return a
    if rb is None:
        return b
    return a if ra <= rb else b

def root_decls(text):
    """{prop: rhs} for the five size properties declared at the ROOT BLOCK's
    own level. Continuation lines are joined, so MenuItem's two-line
    conditional is one expression."""
    src = blank_strings(blank_comments(text))
    depth = 0
    started = False
    res = {}
    pend = None
    for ln in src.split("\n"):
        s = ln.strip()
        if started and depth == 1:
            m = re.match(r'^([A-Za-z_][A-Za-z0-9_]*)\s*:\s*(.*)$', s)
            if m and m.group(1) in PROPS:
                if pend:
                    res.setdefault(pend[0], " ".join(pend[1]).strip())
                pend = (m.group(1), [m.group(2)])
            elif pend is not None:
                if s == "" or s.startswith("}") or re.match(r'^[A-Za-z_][A-Za-z0-9_.]*\s*(:|\{)', s):
                    res.setdefault(pend[0], " ".join(pend[1]).strip())
                    pend = None
                else:
                    pend[1].append(s)
        o, c = ln.count("{"), ln.count("}")
        if not started and o > 0:
            started = True
        depth += o - c
        if started and depth <= 0:
            break
    if pend:
        res.setdefault(pend[0], " ".join(pend[1]).strip())
    return res

def base_type(text):
    for ln in blank_strings(blank_comments(text)).split("\n"):
        m = re.match(r'^([A-Za-z_][A-Za-z0-9_.]*)\s*\{', ln)
        if m:
            return m.group(1).split(".")[-1]
    return None

def classify(rhs):
    r = rhs.strip()
    m = UNIT_RE.match(r)
    if m:
        return ("unit", m.group(1))
    m = COND_RE.search(r)
    if m:
        return ("cond", smaller(m.group(1), m.group(2)))
    if r in PROPS:
        return ("alias", r)
    return ("computed", None)

def sil_floors(t):
    """-> ({axis: unit-or-None}, {axis: provenance string})"""
    floors, prov = {}, {}
    pending = set(AXES)
    seen = set()
    cur = t
    while cur and cur in sysmap and cur not in seen and pending:
        seen.add(cur)
        txt = read(sysmap[cur])
        d = root_decls(txt)
        where = os.path.relpath(sysmap[cur], sdk_qml)
        for axis in sorted(pending):
            cands = [p for p in AXES[axis] if p in d]
            if not cands:
                continue
            units = []
            deferred = False
            for p in cands:
                kind, val = classify(d[p])
                if kind == "alias":
                    # `height: implicitHeight` (Button.qml:68) -- follow the
                    # alias to its sibling in the SAME file. If the target is
                    # declared further up the chain instead, leave the axis
                    # PENDING so the walk continues rather than calling it
                    # computed on the strength of an indirection.
                    if val in d:
                        kind, val = classify(d[val])
                    else:
                        deferred = True
                        continue
                if kind in ("unit", "cond"):
                    units.append(val)
            if not units and deferred:
                continue
            if units:
                u = units[0]
                for v in units[1:]:
                    u = smaller(u, v)
                floors[axis] = u
                prov[axis] = "%s (%s)" % (where, "+".join(cands))
            else:
                floors[axis] = None
                prov[axis] = "%s (%s: computed)" % (where, "+".join(cands))
            pending.discard(axis)
        cur = base_type(txt)
    for axis in sorted(pending):
        floors[axis] = None
        prov[axis] = "no declaration anywhere in the sysroot base chain"
    return floors, prov

# ---- the corpus's own brace walk ----------------------------------------
#
# ONE walk produces all three of: the block-type census, the size bindings
# with their ENCLOSING type, and the _-prefixed DECLARATION sites with their
# enclosing type (limb (iii) needs that last one). Strings are blanked for
# this walk so a brace inside a literal cannot corrupt the depth.
def walk(path):
    raw = read(path)
    src = blank_strings(blank_comments(raw))
    lines = src.split("\n")
    depth = 0
    stack = []
    blocks, binds, decls = [], [], []
    i = 0
    while i < len(lines):
        ln = lines[i]
        top = stack[-1][0] if stack else None
        topln = stack[-1][2] if stack else 0
        s = ln.strip()
        m = re.match(r'^([A-Za-z_][A-Za-z0-9_]*)\s*:\s*(.*)$', s)
        if m and m.group(1) in PROPS:
            prop, rhs = m.group(1), m.group(2)
            j = i
            while rhs.count("(") > rhs.count(")") and j + 1 < len(lines):
                j += 1
                rhs = rhs + " " + lines[j].strip()
            axis = [a for a, ps in AXES.items() if prop in ps][0]
            binds.append((i + 1, top, topln, prop, axis, rhs.strip()))
        dm = re.search(r'(?:^|\s)(?:default\s+)?(?:readonly\s+)?property\s+'
                       r'(?:alias|list<[A-Za-z_][A-Za-z0-9_.]*>|[A-Za-z_][A-Za-z0-9_.]*)\s+'
                       r'(_[A-Za-z][A-Za-z0-9_]*)\b', " " + s)
        if dm:
            decls.append((i + 1, top, dm.group(1), s))
        pos = 0
        while pos < len(ln):
            ch = ln[pos]
            if ch == '{':
                mm = re.search(r'([A-Za-z_][A-Za-z0-9_.]*)\s*$', ln[:pos])
                nm = mm.group(1).split(".")[-1] if mm else "?"
                blocks.append((i + 1, nm))
                stack.append((nm, depth, i + 1))
                depth += 1
            elif ch == '}':
                depth -= 1
                if stack and stack[-1][1] == depth:
                    stack.pop()
            pos += 1
        i += 1
    return blocks, binds, decls

WALK = {}
for p in corpus:
    WALK[p] = walk(p)

inst_types = sorted(set(t for p in corpus for (_, t) in WALK[p][0]) & set(sysmap))
if not inst_types:
    fail("FR-46/ADR-046: the corpus instantiates ZERO types that resolve to a sysroot Silica .qml file.\n"
         "      Either the brace walk has drifted or the corpus is not this app's QML; a floor rule with\n"
         "      no types to judge is a vacuous pass, so it is a FAIL with the number printed\n"
         "      (%d corpus file(s), %d sysroot type(s))." % (len(corpus), len(sysmap)))
    emit_and_exit()

FLOOR, PROV = {}, {}
for t in inst_types:
    FLOOR[t], PROV[t] = sil_floors(t)

FLOORSET = sorted(t for t in inst_types if any(FLOOR[t].values()))

# ---- EXISTENCE FIRST on the derived floor set (MIT-QML-12's idiom) -------
if not FLOORSET:
    fail("FR-46/ADR-046: the DERIVED floor set is EMPTY over %d instantiated Silica type(s). A sysroot\n"
         "      that has moved and turned every type unconstrained must be a loud failure, never a\n"
         "      vacuous pass -- FR-46 would otherwise be asserted about nothing while printing green."
         % len(inst_types))
    emit_and_exit()
if FLOOR.get("BackgroundItem", {}).get("height") is None:
    fail("FR-46/ADR-046: the derived floor set (%d type(s): %s) does not carry a height floor for\n"
         "      BackgroundItem. That declaration -- Sailfish/Silica/BackgroundItem.qml `implicitHeight:\n"
         "      Theme.itemSizeSmall` -- IS BUG-27's floor, the one the 1.6.0 port overrode downward. If\n"
         "      this derivation can no longer see it, the rule cannot convict the defect it was written\n"
         "      for, and a rule that cannot fail on its own defect is not evidence for anything."
         % (len(FLOORSET), " ".join(FLOORSET)))
    emit_and_exit()

# ---- the ordering's completeness guard, DIRECTION 1: derived floors ------
for t in FLOORSET:
    for axis, u in sorted(FLOOR[t].items()):
        if u is not None and rank(u) is None:
            fail("FR-46/ADR-046: the DERIVED floor for %s.%s is Theme.%s, which is not in this rule's\n"
                 "      asserted ordering (%s). The ordering is the ONE input FR-46 cannot derive -- the\n"
                 "      values live in Silica's compiled plugin -- so a unit outside it is a FAIL, NOT a\n"
                 "      ranking. Silica has renamed or added a Theme constant; place it in the ordering\n"
                 "      deliberately, in one visible line. Read from: %s"
                 % (t, axis, u, " < ".join(ORDER), PROV[t][axis]))
if findings:
    emit_and_exit()

# ======================================================================
# PART 2 -- THE NORMAL FORM, OVER THE DERIVED CORPUS
# ======================================================================
#
#   binding ABSENT                          -> PASS, silently. The base type's
#       implicit value applies. THIS IS THE LIMB FR-46 REQUIRES: it exonerates
#       the map band's Buttons, which take the default, and every MenuItem.
#   bare Theme.itemSize* ranked >= floor    -> PASS
#   a WHOLE-BINDING Math.max(Theme.itemSize* >= floor, ...) -> PASS, the tree's
#       own form. WHOLE-BINDING is the load-bearing word, and it is the whole of
#       this limb's repair: the call must OPEN the expression being judged and
#       its MATCHING `)` must be that expression's last non-space character. The
#       limb used to TOKEN-MATCH anywhere in the right-hand side and never look
#       at the outer expression at all, which exonerated
#       `Math.max(Theme.itemSizeSmall, x) * 0.3`, the same over `/ 4`, and
#       `Math.min(y, Math.max(Theme.itemSizeSmall, x))` -- three shapes that
#       land BELOW the derived floor while naming a unit at or above it. Each
#       was SHOWN PASSING on a synthetic tree before this was written and
#       convicted after (NG-67, the treatment `_screenMargin: 0` got at :5886).
#       The span is found by a BALANCED-PAREN SCAN rather than by a fatter
#       regex, deliberately: Math.max NESTS inside Math.min, so a `\)$` anchor
#       would still accept the third shape. The scan is safe on this text
#       because walk() reads it string-blanked, so a `(` inside a literal is
#       already a space and cannot corrupt the depth.
#   visible ? <a PASS shape> : 0            -> PASS. The `: 0` arm is accepted
#       ONLY under a `visible` guard: an item that is not visible has no target.
#       The inner arm is handed to the SAME pass_shape(), so it inherits the
#       whole-binding requirement -- `visible ? Math.max(...) * 0.3 : 0` is a
#       conviction too. That is a SEPARATE CODE PATH and was shown failing
#       separately.
#   anything else                           -> FAIL, printing file, line, type,
#       axis, derived floor and the actual binding.
#
# WHAT SPANNING THE EXPRESSION STILL DOES NOT BUY (:5858-5862, undiminished):
# this limb does not EVALUATE the second argument. `Math.max(Theme.itemSizeSmall,
# x)` with x negative IS a whole-binding Math.max and still passes. A tighter
# shape is still a shape; it is not a measurement.
BARE_RE = re.compile(r'^Theme\.(itemSize[A-Za-z]+)$')
MAX_RE = re.compile(r'^(Math\.max\s*\()\s*Theme\.(itemSize[A-Za-z]+)\b')
VIS_RE = re.compile(r'^visible\s*\?\s*(.*?)\s*:\s*0$')

def max_whole(r):
    """The Theme unit iff `r` IS one Math.max(Theme.itemSize*, ...) call and
    NOTHING ELSE -- the call opens `r` and its matching `)` is `r`'s last
    non-space character. None otherwise, including on unbalanced text."""
    m = MAX_RE.match(r)
    if not m:
        return None
    depth = 0
    i = m.end(1) - 1          # the `(` this Math.max opened; walk to its match
    while i < len(r):
        if r[i] == '(':
            depth += 1
        elif r[i] == ')':
            depth -= 1
            if depth == 0:
                return m.group(2) if r[i+1:].strip() == "" else None
        i += 1
    return None

def pass_shape(r):
    m = BARE_RE.match(r)
    if m:
        return ("bare Theme.%s" % m.group(1), m.group(1))
    u = max_whole(r)
    if u is not None:
        return ("Math.max(Theme.%s" % u, u)
    return (None, None)

n_inst_table = 0
n_inst_floor = 0
for p in corpus:
    for (_, t) in WALK[p][0]:
        if t in FLOOR:
            n_inst_table += 1
        if t in FLOORSET:
            n_inst_floor += 1

checked = []
for p in corpus:
    for (lineno, typ, topln, prop, axis, rhs) in WALK[p][1]:
        if typ in FLOORSET:
            checked.append((p, lineno, typ, topln, prop, axis, rhs))

# ---- the ordering's completeness guard, DIRECTION 2: checked bindings ----
for (p, lineno, typ, topln, prop, axis, rhs) in checked:
    for u in ANYUNIT_RE.findall(rhs):
        if rank(u) is None:
            fail("FR-46/ADR-046: %s:%d binds %s.%s to an expression naming Theme.%s, which is not in this\n"
                 "      rule's asserted ordering (%s). A unit this rule cannot RANK is a FAIL, not a\n"
                 "      ranking -- it would otherwise be compared against the floor by accident.\n"
                 "      binding: %s" % (relc(p), lineno, typ, prop, u, " < ".join(ORDER), rhs))
if findings:
    emit_and_exit()

conv = []
exo = {"nofloor": [], "bare": [], "max": [], "ch": []}
blocksites = set()
n_visguard = 0
for (p, lineno, typ, topln, prop, axis, rhs) in checked:
    blocksites.add((relc(p), topln))
    floor = FLOOR[typ][axis]
    if floor is None:
        exo["nofloor"].append("%s:%d  %s %s = %s  (no derivable floor on that axis: %s)"
                              % (relc(p), lineno, typ, prop, rhs, PROV[typ][axis]))
        continue
    # The `visible ? <a PASS shape> : 0` form is tried FIRST, so that limb is
    # EXERCISED and counted rather than being shadowed by the Math.max limb
    # matching the same line -- a permissive limb nothing ever takes is a limb
    # nobody has checked. The reported BUCKET is still the inner shape, which
    # is how ADR-046 Part 3 counts RadiusHeader.qml:95.
    guard = ""
    vm = VIS_RE.match(rhs)
    shape, unit = (None, None)
    if vm:
        shape, unit = pass_shape(vm.group(1).strip())
        if shape is not None:
            guard = "visible-guarded "
    if shape is None:
        shape, unit = pass_shape(rhs)
    if shape is None or rank(unit) is None or rank(unit) < rank(floor):
        why = ("Theme.%s ranks BELOW the derived floor Theme.%s" % (unit, floor)) if unit else \
              "the binding is not one of the normal forms above"
        conv.append((relc(p), lineno, typ, prop, axis, floor, rhs, why))
    else:
        if guard:
            n_visguard += 1
        bucket = "ch" if axis == "contentHeight" else ("bare" if shape.startswith("bare") else "max")
        exo[bucket].append("%s:%d  %s %s = %s  [%s%s >= floor Theme.%s]"
                           % (relc(p), lineno, typ, prop, rhs, guard, shape, floor))

for (f, lineno, typ, prop, axis, floor, rhs, why) in conv:
    fail("FR-46/NFR-07/AC-15.34: %s:%d -- a %s block overrides Silica's own implicit touch dimension\n"
         "      DOWNWARD, or to a shape this rule cannot rank against it.\n"
         "        axis           : %s   (bound here as `%s`)\n"
         "        derived floor  : Theme.%s   -- READ FROM %s, not written down in this gate\n"
         "        actual binding : %s\n"
         "        why            : %s\n"
         "      FR-46: no Silica base type's implicit touch dimension is overridden downward. Silica has\n"
         "      already answered this question for this type; an app that answers it again, smaller, is\n"
         "      shipping a target a finger cannot reliably land on (NFR-07). The normal forms that pass\n"
         "      are: the binding ABSENT (take the default); a bare Theme.itemSize* at or above the floor;\n"
         "      Math.max(Theme.itemSize*, <your expression>) at or above the floor AS THE WHOLE BINDING --\n"
         "      the call must open the expression and its matching `)` must end it, so a Math.max merely\n"
         "      CONTAINED in a larger expression (`Math.max(...) * 0.3`, `... / 4`,\n"
         "      `Math.min(y, Math.max(...))`) is a conviction, not a pass; and `visible ? <one of those>\n"
         "      : 0`. Do NOT add an exception here."
         % (f, lineno, typ, axis, prop, floor, PROV[typ][axis], rhs, why))

# ======================================================================
# PART 4 (change-set row 27) -- THE WIDENED SILICA-PRIVATE RULE
# ======================================================================
#
# IT CANNOT BE A STRAIGHT SCOPE EXTENSION, and both reasons were MEASURED on
# this tree before the rule was written. Either one breaks the naive widening:
#
#  1. THE APP LEGITIMATELY USES ITS OWN _ MEMBERS, INSIDE THE MAP-SURFACE
#     CLOSURE. qml/components/MapTileGrid.qml declares `_tileSize`/`_factor`
#     and reads `root._tileSize`. The replaced MapPage.qml rule's pattern is
#     `\._[a-z]`; extending THAT PATTERN to MIT-QML-12's derived closure --
#     which that gate's own comment records as containing MapTileGrid -- FAILS
#     ON A CORRECT FILE. This block prints the count that pattern WOULD have
#     matched tree-wide on every run, so the claim stays a measurement.
#  2. ONE APP-DECLARED NAME COLLIDES WITH A SILICA PRIVATE. Over the sysroot's
#     Silica .qml files, the app declares exactly one name Silica also declares
#     -- `_pageActive` (this app's is on an Image delegate in MapTileGrid.qml;
#     Silica's is on private/PulleyMenuBase.qml, an unrelated type). A pure
#     name-set rule WITHOUT a declared-here limb FAILS ON A CORRECT FILE, and
#     that exemption is exercised EXACTLY ONCE -- so the exercise count is
#     PINNED at >= 1 below rather than described, because an exemption nothing
#     exercises is a hole nobody has looked through.
#
# THREE LIMBS, over the same derived corpus, and the rule LEARNS THE DIFFERENCE
# BEFORE IT JUDGES:
#   (i)   DERIVED SILICA-PRIVATE NAME SET -- every _-prefixed member declared
#         by any .qml under $SDK_QML/Sailfish/Silica. Any occurrence in the
#         corpus, IN ANY POSITION (binding, dotted read, bare reference), is a
#         FAIL unless the enclosing FILE declares that name itself.
#   (ii)  BINDING LIMB -- `^\s*_name\s*:` where _name is not declared in that
#         file, EVEN IF the sysroot scan never saw the name. THIS IS THE HOLE
#         AC-15.42 NAMES, and it is what catches `_screenMargin: 0`.
#   (iii) SHADOW LIMB -- `property <type> _name` where _name is in the derived
#         Silica set AND the enclosing block is a Silica type, so (ii) cannot
#         be evaded by declaring the name first.
#
# CYCLE 9 ADDS TWO MORE CLAUSES BELOW, and §7.19.1 has since ruled that
# (i)/(ii)/(iii) are "ONE LIMB WEARING THREE HATS" -- three sufficient
# conditions on the same predicate, the app NAMING something _-prefixed. The
# two new ones are different predicates, which is why they are separate limbs
# and why their demonstrations do not discharge one another:
#   (iv)  PRIVATE-IMPORT CLOSURE -- the REACH half. No file under qml/ imports
#         a module URI Silica publishes privately (derived from the sysroot).
#         Catches `import Sailfish.Silica.private 1.0` + `DragFilter.
#         screenMargin: 0`, which names nothing _-prefixed.
#   (vi)  DELEGATION LIMB -- no file under qml/ writes any member of the
#         REACTING SET derived from Silica's own source (today:
#         `preventStealing`). Catches the case where the app names a PUBLIC
#         thing and SILICA performs the private act on its behalf.
#   (v)   IS NOT BUILT -- the derived changed-handler-name closure, owed from
#         cycle 8 and out of scope for cycle 9. It is named here so that its
#         absence is a recorded gap rather than an unnoticed one.
#
# READ ON COMMENT-BLANKED BUT STRING-INTACT TEXT, deliberately: a Silica
# private named inside a string literal in this app's QML is either a
# `Binding { property: "_screenMargin" }` evasion or dead text, and both are
# things a human should look at. FAIL CLOSED is the right direction for a
# prohibition rule, and this is the one place in this block where strings are
# NOT blanked.
#
# NO _-PREFIXED SILICA MEMBER IS READ BY THIS RULE AS A WAY OF DERIVING
# ANYTHING ABOUT APP BEHAVIOUR. The sysroot is read as TEXT to build a name
# set. That is not the app binding a private, and the distinction is the whole
# of NG-79.
DECL_RE = re.compile(r'(?:^|\s)(?:default\s+)?(?:readonly\s+)?property\s+'
                     r'(?:alias|list<[A-Za-z_][A-Za-z0-9_.]*>|[A-Za-z_][A-Za-z0-9_.]*)\s+'
                     r'(_[A-Za-z][A-Za-z0-9_]*)\b')
FUNC_RE = re.compile(r'(?:^|\s)function\s+(_[A-Za-z][A-Za-z0-9_]*)\s*\(')
SIG_RE = re.compile(r'(?:^|\s)signal\s+(_[A-Za-z][A-Za-z0-9_]*)\b')
TOK_RE = re.compile(r'(?<![A-Za-z0-9_])(_[A-Za-z][A-Za-z0-9_]*)')
BIND_RE = re.compile(r'^\s*(_[A-Za-z][A-Za-z0-9_]*)\s*:')

def declared_names(text):
    return set(DECL_RE.findall(text)) | set(FUNC_RE.findall(text)) | set(SIG_RE.findall(text))

sil_priv = set()
for p in sys_files:
    sil_priv |= declared_names(read(p))
if not sil_priv:
    fail("NG-79/AC-15.42: ZERO _-prefixed members were derived from %d sysroot Silica .qml file(s). An\n"
         "      empty name set makes limb (i) pass on everything while printing green, which is the\n"
         "      vacuous pass RULING 11 C2 forbids." % len(sys_files))
    emit_and_exit()

# The Silica TYPE set, for limb (iii)'s "enclosing block is a Silica type".
# Derived the same way the FR-27 gate derives its provider list: the qmldir,
# plugins.qmltypes, and the .qml filenames -- never a hand list.
silica_types = set(sysmap)
qmldir = os.path.join(sil_root, "qmldir")
if os.path.isfile(qmldir):
    for ln in read(qmldir).splitlines():
        parts = ln.split()
        if len(parts) == 3 and re.match(r'^[0-9]+\.[0-9]+$', parts[1]) and parts[2].endswith(".qml"):
            silica_types.add(parts[0])
        elif len(parts) == 4 and parts[0] in ("singleton", "internal") and re.match(r'^[0-9]+\.[0-9]+$', parts[2]):
            silica_types.add(parts[1])
qtypes = os.path.join(sil_root, "plugins.qmltypes")
if os.path.isfile(qtypes):
    silica_types |= set(re.findall(r'"Sailfish\.Silica/([A-Za-z_][A-Za-z0-9_]*)\s+[0-9.]+"', read(qtypes)))

app_decl = {}
for p in exec_corpus:
    app_decl[p] = declared_names(blank_comments(read(p)))
app_names = set()
for v in app_decl.values():
    app_names |= v
collide = sorted(app_names & sil_priv)

n_i = n_ii = n_iii = 0
n_exempt = 0
exempt_sites = []
naive_hits = 0
# H1: the LINE-SHAPED limbs read .qml AND .js. Limb (iii) does not, and the
# reason is structural rather than a scoping preference -- it consumes WALK,
# a QML OBJECT walk, and its predicate is literally "the ENCLOSING BLOCK is a
# Silica type", which a .js file has no way to have. What limb (iii) adds over
# limb (ii) is an anti-evasion backstop (declare the name locally, then bind
# it); limb (ii) itself is flat and DOES read .js, so the .js half of that
# predicate is covered by (ii) and not by nothing.
for p in exec_corpus:
    bc = blank_comments(read(p))
    here = app_decl[p]
    for i, ln in enumerate(bc.split("\n"), 1):
        if re.search(r'\._[a-z]', ln):
            naive_hits += 1
        for m in TOK_RE.finditer(ln):
            nm = m.group(1)
            if nm not in sil_priv:
                continue
            if nm in here:
                n_exempt += 1
                exempt_sites.append("%s:%d %s" % (relc(p), i, nm))
                continue
            n_i += 1
            fail("NG-79/ADR-010/AC-15.42 limb (i): %s:%d names `%s`, which is a SILICA-PRIVATE member\n"
                 "      (derived: it is declared by one of the %d .qml files under\n"
                 "      $SDK_QML/Sailfish/Silica) and is NOT declared by this file. Silica's _-prefixed\n"
                 "      members are not API: they change between releases with no deprecation, and this\n"
                 "      app has already been bitten once by adapting to Silica's internals instead of to\n"
                 "      its published surface. In particular `_screenMargin` is Silica's screen-edge drag\n"
                 "      margin: suppressing it buys a tap BY TAKING INPUT AWAY FROM THE COMPOSITOR at the\n"
                 "      one screen edge the user needs for system gestures, which is not a fix.\n"
                 "      at: %s" % (relc(p), i, nm, len(sys_files), ln.strip()))
        bm = BIND_RE.match(ln)
        if bm and bm.group(1) not in here:
            n_ii += 1
            fail("NG-79/AC-15.42 limb (ii): %s:%d BINDS `%s`, a _-prefixed member this file does not\n"
                 "      declare. This limb does not consult the derived name set at all -- it is the hole\n"
                 "      AC-15.42 names, and it closes the case where the sysroot scan misses a private or\n"
                 "      a future Silica release adds one. If the member is genuinely this component's own,\n"
                 "      declare it in this file and the limb exempts it.\n"
                 "      at: %s" % (relc(p), i, bm.group(1), ln.strip()))
    for (lineno, encl, nm, txt) in (WALK[p][2] if p in WALK else ()):
        if nm in sil_priv and encl in silica_types:
            n_iii += 1
            fail("NG-79/AC-15.42 limb (iii): %s:%d declares `%s` on a %s block -- a SILICA type -- and\n"
                 "      `%s` is in the derived Silica-private name set. Declaring the name locally is\n"
                 "      exactly how limb (ii) would be evaded, and shadowing a Silica private on a Silica\n"
                 "      type is ambiguous at best and a silent override at worst.\n"
                 "      at: %s" % (relc(p), lineno, nm, encl, nm, txt))

if n_exempt < 1:
    fail("NG-79/AC-15.42 (RULING 11 C3): the declared-here exemption was exercised ZERO times over the\n"
         "      %d-file corpus. That exemption is the only thing standing between limb (i) and a correct\n"
         "      file, and an exemption nothing exercises is an escape hatch nobody has looked through --\n"
         "      so it is PINNED at >= 1 rather than described. On the tree this rule was written against\n"
         "      it fires on `_pageActive` in qml/components/MapTileGrid.qml (the app's own, on an Image\n"
         "      delegate; Silica's is on private/PulleyMenuBase.qml, an unrelated type) and nowhere else.\n"
         "      If the collision has genuinely gone, that is a real change and the pin moves with it, in\n"
         "      one visible line, with a reason." % len(exec_corpus))

# ======================================================================
# LIMB (iv) -- THE PRIVATE-IMPORT CLOSURE (the REACH half of the fifth
# spelling).  THREAT_MODEL.md v1.16.0 §7.21.1; NG-92; AC-16.49 is recorded as
# SATISFIED BY THIS LIMB rather than duplicated.
# ======================================================================
#
# WHAT IT IS FOR. Limbs (i)/(ii)/(iii) all key on the app NAMING something
# _-prefixed. `DragFilter.screenMargin: 0` names nothing _-prefixed, so none of
# them is engaged -- not defeated, NOT ENGAGED. But an ATTACHED TYPE MUST
# RESOLVE IN THE FILE THAT USES IT: `DragFilter` is unreachable from anything
# under qml/ unless that file imports the module that publishes it. So the rule
# does NOT enumerate USES. It bars THE ONE ENABLING LINE, and its completion
# criterion is THE MODULE SYSTEM'S OWN STATEMENT OF WHAT IT PUBLISHES rather
# than anyone's recollection of which attached properties exist.
#
# 🔴 DO NOT "FIX" THIS BY ADDING `DragFilter`, `DragFilter.screenMargin` OR ANY
# OTHER ATTACHED-PROPERTY NAME TO THE _-PREFIXED NAME SET ABOVE. That patch is
# refused BY NAME at THREAT_MODEL.md §7.19.1: it is a hand-maintained list
# whose completion criterion is "someone thought of all of them", which is the
# MIT-QML-12 failure mode this whole section exists to stop repeating.
#
# THE SET IS DERIVED, FROM THE SYSROOT THIS BLOCK HAS ALREADY OPENED (no new
# input), from three independent statements of non-publication:
#   (a) every `exports:` URI in Sailfish/Silica/plugins.qmltypes that is NOT
#       the module's own public URI (the `module` line of its qmldir);
#   (b) every subdirectory named `private` under the Silica root, which
#       contributes the URI <module>.<dotted relative path>;
#   (c) every `internal` line in the qmldir. An `internal` entry whose file
#       lives in a SUBDIRECTORY contributes that subdirectory's URI; an
#       `internal` entry in the module's own directory names a type that is
#       exported under NO uri at all, so there is no import line to bar and it
#       contributes none -- the COUNT is printed either way, so the day one
#       appears it is visible rather than silently dropped.
# On the pinned sysroot (a) is 43 public / 45 non-public, (b) is one directory,
# (c) is zero, and the derived set has LENGTH 1: Sailfish.Silica.private.
# A DERIVED SET OF LENGTH 0 IS A FAIL, printed -- existence first, exactly as
# the corpus, the floor table and the _-name set above are.
qmldir_txt = read(qmldir) if os.path.isfile(qmldir) else ""
mod_uri = ".".join(os.path.relpath(sil_root, sdk_qml).split(os.sep))
for ln in qmldir_txt.splitlines():
    parts = ln.split()
    if len(parts) == 2 and parts[0] == "module":
        mod_uri = parts[1]

priv_uris = set()
n_exp_pub = n_exp_priv = 0
qtypes_txt = read(qtypes) if os.path.isfile(qtypes) else ""
for u in re.findall(r'"([A-Za-z_][A-Za-z0-9_.]*)/[A-Za-z_][A-Za-z0-9_]*\s+[0-9.]+"', qtypes_txt):
    if u == mod_uri:
        n_exp_pub += 1
    else:
        n_exp_priv += 1
        priv_uris.add(u)
n_priv_dirs = n_priv_qml = 0
for dp, dn, fn in os.walk(sil_root):
    rel = os.path.relpath(dp, sil_root)
    if rel == "." or os.path.basename(dp) != "private":
        continue
    n_priv_dirs += 1
    n_priv_qml += len([f for f in fn if f.endswith(".qml")])
    priv_uris.add(mod_uri + "." + ".".join(rel.split(os.sep)))
n_internal = 0
for ln in qmldir_txt.splitlines():
    parts = ln.split()
    if len(parts) >= 3 and parts[0] == "internal":
        n_internal += 1
        d = os.path.dirname(parts[-1].replace("\\", "/"))
        if d:
            priv_uris.add(mod_uri + "." + d.replace("/", "."))
priv_uris.discard(mod_uri)

if not priv_uris:
    fail("NG-79/AC-15.42 limb (iv): ZERO private module URIs were DERIVED from %s (plugins.qmltypes\n"
         "      exports: %d public / %d non-public; `private` directories: %d; qmldir `internal` lines:\n"
         "      %d). An empty set makes the import bar pass on every file while printing green, which is\n"
         "      the vacuous pass RULING 11 C2 forbids. Existence first: the set's LENGTH is the claim."
         % (sil_root, n_exp_pub, n_exp_priv, n_priv_dirs, n_internal))
    emit_and_exit()

# The leading dot is the .js spelling. A QML file writes `import X 1.0`; a JS
# resource the engine executes writes `.import X 1.0 as Y`, which is the SAME
# enabling line in the same module system and would otherwise be invisible to
# a rule anchored on `import` alone (H1's twin, found while fixing it).
IMPORT_RE = re.compile(r'^\s*\.?import\s+([A-Za-z_][A-Za-z0-9_.]*)')
n_iv = 0
iv_per_file = {}
for p in exec_corpus:
    bc = blank_comments(read(p))
    c = 0
    for i, ln in enumerate(bc.split("\n"), 1):
        m = IMPORT_RE.match(ln)
        if not m:
            continue
        uri = m.group(1)
        # A submodule of a private URI is barred too (err closed): importing
        # Sailfish.Silica.private.Foo is importing a private URI.
        hit = next((u for u in sorted(priv_uris) if uri == u or uri.startswith(u + ".")), None)
        if hit is None:
            continue
        c += 1
        n_iv += 1
        fail("NG-79/AC-15.42 limb (iv): %s:%d IMPORTS `%s`, a module URI Silica publishes PRIVATELY\n"
             "      (derived from the sysroot: it is a non-public `exports:` URI in plugins.qmltypes,\n"
             "      and/or the `private` subtree, and/or a qmldir `internal` entry -- derived set of %d:\n"
             "      %s). This is the ENABLING LINE for the fifth spelling: an attached type must resolve\n"
             "      IN THE FILE THAT USES IT, so `DragFilter.screenMargin: 0` -- Silica's screen-edge drag\n"
             "      filter, narrowed by the application, with no _-prefixed token anywhere for limbs (i),\n"
             "      (ii) or (iii) to see -- becomes reachable from qml/ only through this one import. The\n"
             "      rule bars the import, not a list of uses, because the module system states what it\n"
             "      publishes and a list of attached-property names would only state what someone\n"
             "      remembered (THREAT_MODEL.md §7.19.1 refuses that patch by name).\n"
             "      at: %s" % (relc(p), i, uri, len(priv_uris), " ".join(sorted(priv_uris)), ln.strip()))
    iv_per_file[p] = c

# ======================================================================
# LIMB (vi) -- THE DELEGATION LIMB.  THREAT_MODEL.md v1.16.0 §7.21.1
# RULING 1; MIT-QML-06(c)(vi); NG-92; T-Q47, T-Q48.
# ======================================================================
#
# THE SPELLING IT EXISTS FOR IS `AttributionLabel { preventStealing: true }`.
# `preventStealing` is a PLAIN PUBLIC QQuickMouseArea property. The application
# names nothing private and imports nothing private, so limbs (i)-(iv) are all
# structurally incapable of seeing it. SILICA then performs the private act on
# the application's behalf, FROM ITS OWN FILE:
#     BackgroundItem.qml:65  onPreventStealingChanged: if (preventStealing) item.DragFilter.end()
# The hazard travels by REACH (limb (iv), from a DECLARATION) and by DELEGATION
# (this limb, from the LIBRARY'S SOURCE). The limb is not defeated -- it is not
# engaged.
#
# FIRST DERIVE, THEN ENFORCE SOMETHING FLATTER THAN THE DERIVATION.
#
# THE DERIVATION is the justification and the review trigger, and it is
# COMPUTED ON EVERY RUN, never listed: the REACTING SET is every property P
# such that a Silica .qml carries a handler keyed on P whose BODY REACHES a
# DragFilter member. Mechanically: find `on<X>Changed` handlers, take the
# handler's body (a braced block, or the rest of the line plus the
# more-indented continuation lines, so the two-line form is inside the body),
# keep the ones whose body contains `DragFilter`, and map the handler name back
# to the property -- QML upper-cases the first ALPHABETIC character, so the
# inverse lower-cases it (`onPreventStealingChanged` -> `preventStealing`,
# `on_FooChanged` -> `_foo`).
#
# ONLY HANDLERS AT THE FILE'S ROOT BLOCK LEVEL (brace depth 1) ENTER THE
# ENFORCED SET, and the ones below it are EXCLUDED.
#
# 🔴 THE JUSTIFICATION IS EMPIRICAL, NOT STRUCTURAL, AND CYCLE-9 REVIEW WAS
# RIGHT TO SAY SO. What stood here claimed that depth 1 keys on "a property of
# the type the file defines" while a deeper handler keys on "a grouped
# sub-property or a private child object". THAT GENERAL CLAIM IS FALSE OF QML,
# and two shapes falsify it without straining:
#   - `Connections { target: root; onWedgeChanged: ... }` sits at depth 2 and
#     keys on the FILE'S OWN PUBLIC property, which is exactly the thing an
#     application can write on an instance. Depth alone cannot tell it from a
#     grouped sub-property.
#   - a `property alias wedge: inner.thing` forwarding shape makes the handler
#     print the ALIASED name, so the token an application would actually write
#     appears NOWHERE in the derived set.
# What is true is narrower and is a statement about THIS PINNED SYSROOT, not
# about the language: the depth-1 cut is correct HERE because the two handlers
# it excludes have been read and are `drag.active` at private/SliderBase.qml
# (a read-only grouped sub-property -- `isReadonly: true` on QQuickDrag in the
# pinned plugins.qmltypes, so not application-writable at all) and `x` on that
# file's own private `draggable` Item. The restriction therefore rests on the
# CONTENT of the exclusion set, which means the set itself has to be pinned --
# see the FAIL below, which is what makes this an argument rather than a note.
#
# WHAT THE RESTRICTION BUYS, COMPUTED ON EVERY RUN AND NEVER WRITTEN DOWN.
# Without it, `active` and `x` join the reacting set and their flat token bars
# run over the shipped tree. The cost is printed below as (line, property)
# PAIRS -- the unit the enforcement loop actually counts, one FAIL per pair --
# because a raw line count is a different quantity and cycle-9 review caught
# this instrument's own escalation quoting the raw grep figure (59) where the
# instrument-faithful one is smaller. It is not restated here as a number at
# all: the run prints it.
#
# MEASURED ON THE PINNED SYSROOT: `DragFilter` occurs in SIX .qml files
# (BackgroundItem, Button, Switch, TextSwitch, private/KeypadButton,
# private/SliderBase); all six carry `onPreventStealingChanged`; the reacting
# set has EXACTLY ONE member, `preventStealing`, reached from FOUR PUBLIC types
# (BackgroundItem.qml:65, Button.qml:66, Switch.qml:51, TextSwitch.qml:163) and
# two private ones. ARCHITECTURE.md §22.13 named THREE of the four -- Switch
# was missed -- and that miss is the entire argument for deriving the set on
# every run instead of writing it down. A set of length 0 is a FAIL.
#
# THE ENFORCED RULE IS DELIBERATELY FLAT, NOT TYPE-AWARE: no file under qml/
# assigns, binds or writes any member of the reacting set -- declaratively,
# imperatively, or via Qt.binding, Connections, PropertyChanges or a State --
# ON ANY OBJECT WHATSOEVER. Today that reduces to: THE TOKEN
# `preventStealing` DOES NOT OCCUR IN ANY FILE THAT SHIPS UNDER qml/. The
# baseline is not written here as a number -- the per-file table below prints
# one row per shipped file and the corpus lengths beside it, so the claim and
# its denominator are re-derived on every run.
#
# 🔴 DO NOT MAKE IT TYPE-AWARE. "...on an instance of a Silica type whose own
# .qml reacts to it" would need TRANSITIVE COMPONENT RESOLUTION
# (AttributionLabel -> BackgroundItem) -- precisely the locator machinery T-Q40
# DESCOPED and which MIT-QML-20/G3 BAR FROM BEING CITED. A rule that cannot be
# cited is not a mitigation. The flat rule needs no type resolution, has a
# measured zero baseline and ERRS CLOSED. Its one false positive -- a
# `preventStealing` written on a NON-Silica object -- is ACCEPTED KNOWINGLY,
# because NG-82 already bars new MouseAreas so this application has no
# legitimate use for the word; if one ever arises it is admitted by a revision
# naming the line, not by widening the rule here.
#
# THE SUBJECT IS WHAT APPLICATION QML *WRITES*, NOT WHAT THE RUNNING APP DOES,
# and that is not a softening -- the wider reading is ALREADY FALSE ON THE
# SHIPPED TREE. Silica's own ContextMenu.qml:159 sets
# `_parentMouseArea.preventStealing = active`, and its `_findBackgroundItem()`
# at :233-249 WALKS THE OBJECT TREE for anything with a `preventStealing`
# property, so opening either ComboBox on SettingsPage ENDS THE DRAG FILTER ON
# THAT ITEM TODAY, in 1.7.0, WITH NO APPLICATION TOKEN INVOLVED. That is Silica
# doing it to itself, by design, and it is OUT OF SCOPE BY CONSTRUCTION. A rule
# stated over the running app's behaviour would be false on a correct tree,
# which is a rule nobody can keep.
#
# THE CORPUS IS EVERY FILE THAT SHIPS UNDER qml/, NOT EVERY *.qml.
# Cycle-9 review, H1: this limb's property is stated over `qml/` and was
# enforced over `*.qml`, with NO compensating control -- `sailfishapp.prf:41`
# is `qml.files = qml`, which deploys the directory wholesale, so
# `qml/components/grab.js` holding `item.preventStealing = true`, imported and
# called, shipped and scored exit 0. Widening was chosen over naming the gap
# because a named gap with a live deployment path behind it is a gap, and
# because the widening is a CORPUS change and not a new parser: this limb is a
# flat literal-token bar over comment-blanked text, and the comment and string
# grammar it depends on is the one JS and QML share. The stripper's regex and
# template-literal handling, added in the same cycle, is what makes that true
# of .js in practice rather than only in principle -- `.js` is where regex
# literals actually live. Files with any other extension ship too and are read
# RAW by this limb, so the corpus needs no extension allowlist to fall behind.
#
# WHAT LIMB (vi) DOES NOT REACH -- named here so it is not discovered at
# review:
#   - a reaction implemented in Silica's COMPILED PLUGIN rather than in a .qml.
#     This limb reads .qml source only; sailfishsilicaplugin is not read.
#   - a file the application ships from OUTSIDE qml/ and loads at runtime. The
#     corpus is derived from one walk of the deployed directory; another
#     `INSTALLS` rule elsewhere in the .pro would put executable text somewhere
#     this walk never reaches, and nothing here would notice.
#   - Silica reaching the property BY NAME ON A FOREIGN OBJECT FOUND BY A TREE
#     WALK -- the ContextMenu case above. No application token is involved, so
#     there is nothing under qml/ for this limb to see.
#   - a COMPUTED string property access (`obj["prevent" + "Stealing"] = true`,
#     `Binding { property: someVar }`). The literal token bar is read on
#     comment-blanked but STRING-INTACT text, so a literal string spelling IS
#     caught; a computed one is not.
#   - a FUTURE SILICA RELEASE adding a reacting property. The derivation runs
#     on every run, so a new one enters the set automatically -- but only for
#     the sysroot that is PINNED. The terminating condition of this limb is the
#     SYSROOT VERSION PIN, and nothing here notices a device running another.
HANDLER_RE = re.compile(r'(?<![A-Za-z0-9_])on([A-Za-z0-9_]*[A-Za-z][A-Za-z0-9_]*)Changed\s*:')

def handler_to_prop(x):
    # QML upper-cases the first ALPHABETIC character to form the handler name;
    # invert exactly that, so `on_FooChanged` -> `_foo` and not `_Foo`.
    for k, ch in enumerate(x):
        if ch.isalpha():
            return x[:k] + ch.lower() + x[k+1:]
    return x

react = {}
react_excl = []
react_excl_id = []
n_drag_files = 0
for p in sys_files:
    t = blank_strings(blank_comments(read(p)))
    if "DragFilter" not in t:
        continue
    n_drag_files += 1
    depth_at = []
    d = 0
    for ch in t:
        depth_at.append(d)
        if ch == '{':
            d += 1
        elif ch == '}':
            d -= 1
    lines = t.split("\n")
    starts = []
    off = 0
    for ln in lines:
        starts.append(off)
        off += len(ln) + 1
    for m in HANDLER_RE.finditer(t):
        st = m.start()
        lineno = t.count("\n", 0, st)
        j = m.end()
        while j < len(t) and t[j] in ' \t':
            j += 1
        if j < len(t) and t[j] == '{':
            k, dd = j, 0
            while k < len(t):
                if t[k] == '{':
                    dd += 1
                elif t[k] == '}':
                    dd -= 1
                    if dd == 0:
                        k += 1
                        break
                k += 1
            body = t[j:k]
        else:
            hind = len(lines[lineno]) - len(lines[lineno].lstrip())
            body = t[m.end():starts[lineno] + len(lines[lineno])]
            q = lineno + 1
            while q < len(lines):
                s = lines[q]
                if s.strip() == "":
                    body += "\n" + s
                    q += 1
                    continue
                if len(s) - len(s.lstrip()) > hind:
                    body += "\n" + s
                    q += 1
                    continue
                break
        if "DragFilter" not in body:
            continue
        prop = handler_to_prop(m.group(1))
        site = "%s:%d [%s]" % (os.path.relpath(p, sil_root), lineno + 1,
                               "PUBLIC" if os.path.dirname(p) == sil_root else "private")
        if depth_at[st] == 1:
            react.setdefault(prop, []).append(site)
        else:
            react_excl.append("%s:%d %s (brace depth %d)"
                              % (os.path.relpath(p, sil_root), lineno + 1, prop, depth_at[st]))
            react_excl_id.append((os.path.relpath(p, sil_root), prop))

# ---- THE EXCLUSION MULTISET IS PINNED, BECAUSE THE RESTRICTION RESTS ON IT
#
# Cycle-9 review, M2: the exclusions were PRINTED and nothing more, so a new
# one could arrive inside a `note:` on a green run -- and since the depth-1
# restriction is justified by having READ these two and found them
# unwritable, a third arriving unread would hollow out the justification
# silently. The pin is on IDENTITY (file, property), not on line number:
# the sysroot is version-pinned so the lines are stable, but the lines are
# the part most likely to move for a reason nobody cares about, and pinning
# them would turn a sysroot patch release into a false FAIL.
#
# A CHANGE IN EITHER DIRECTION IS A FAIL. An addition is an unread exclusion.
# A REMOVAL matters just as much: it means a handler this argument described
# as not-application-writable has moved to depth 1 and is now ENFORCED, which
# is a widening of a flat token bar over the shipped tree and must not arrive
# quietly either.
#
# AND IT IS A MULTISET, NOT A SET (cycle-9 RE-REVIEW, M5). The pin was a
# python set, so a THIRD excluded handler with the SAME (file, property)
# identity as one already pinned changed nothing it compared: the printed
# count went 2 -> 3, the pin stayed satisfied and the gate exited 0 -- while
# the very line that printed the 3 said "the SET IS PINNED -- a change in
# either direction is a FAIL, not a note". Reproduced here before it was
# fixed, on a WRITABLE COPY of the version-pinned sysroot under $TMPDIR with
# SDK_QML pointed at it, by adding one more depth-2 `onActiveChanged` whose
# body names DragFilter to private/SliderBase.qml: count 2 -> 3, exit 0.
# Either the code matches the comment or the comment matches the code; the
# comment was right, so the code moved. Multiplicity is carried as a sorted
# TUPLE and the diff below is a multiset diff.
EXCL_PIN = (("private/SliderBase.qml", "active"),
            ("private/SliderBase.qml", "x"))
excl_now = tuple(sorted(react_excl_id))
if excl_now != EXCL_PIN:
    # A MULTISET DIFFERENCE: an item present twice on one side and once on the
    # other must appear in the report, which a set difference cannot say.
    def _msdiff(xs, ys):
        rest = list(ys)
        out = []
        for x in xs:
            if x in rest:
                rest.remove(x)
            else:
                out.append(x)
        return sorted(out)
    added = _msdiff(excl_now, EXCL_PIN)
    gone = _msdiff(EXCL_PIN, excl_now)
    fail("NG-79/AC-15.42 limb (vi): the MULTISET of handlers EXCLUDED by the root-block (depth 1)\n"
         "      restriction has CHANGED. Pinned: %s. Derived on this run: %s.\n"
         "      ADDED (an exclusion nobody has read): %s\n"
         "      GONE (now ENFORCED as a flat token bar over every shipped file): %s\n"
         "      The depth-1 restriction is not justified structurally -- depth cannot distinguish a\n"
         "      `Connections { target: root; on<X>Changed: ... }` at depth 2 on the file's own public\n"
         "      property from a grouped sub-property. It is justified by the CONTENT of exactly these\n"
         "      exclusions having been read. A change to the set is a change to the argument, so it is\n"
         "      re-stated deliberately, in one visible line, with a reason -- never inside a note on a\n"
         "      green run."
         % (", ".join("%s %s" % t for t in sorted(EXCL_PIN)),
            ", ".join("%s %s" % t for t in excl_now) or "(none)",
            ", ".join("%s %s" % t for t in added) or "(none)",
            ", ".join("%s %s" % t for t in gone) or "(none)"))

if not react:
    fail("NG-79/AC-15.42 limb (vi): the REACTING SET derived from the sysroot is EMPTY (%d of %d Silica\n"
         "      .qml file(s) carry a `DragFilter` token; %d handler(s) were excluded as not being on the\n"
         "      file's own root block). An empty set makes the delegation limb pass on everything while\n"
         "      printing green. The derivation IS the justification for this limb, so a derivation that\n"
         "      yields nothing is a FAIL with the numbers printed, never a silent pass (RULING 11 C2)."
         % (n_drag_files, len(sys_files), len(react_excl)))
    emit_and_exit()

REACT_TOK = dict((prop, re.compile(r'(?<![A-Za-z0-9_])' + re.escape(prop) + r'(?![A-Za-z0-9_])'))
                 for prop in react)

# ---- WHAT THE ROOT-BLOCK RESTRICTION COSTS, MEASURED ON THIS RUN --------
#
# The excluded properties, run through THE SAME per-line token bar the
# enforcement loop uses, over THE SAME corpus, counted in the unit the
# enforcement loop emits: one FAIL per (line, property) PAIR. This is the
# figure the restriction is weighed against, and it is computed rather than
# written so it cannot be quoted stale -- cycle-9 review found this
# instrument's own escalation citing a raw grep line count instead.
excl_props = sorted(set(prop for (_f, prop) in react_excl_id))
EXCL_TOK = dict((prop, re.compile(r'(?<![A-Za-z0-9_])' + re.escape(prop) + r'(?![A-Za-z0-9_])'))
                for prop in excl_props)
excl_pairs = 0
excl_lines = set()
excl_files = set()
for p in exec_corpus + ship_other:
    txt = read(p) if p in ship_other else blank_comments(read(p))
    for i, ln in enumerate(txt.split("\n"), 1):
        for prop in excl_props:
            if EXCL_TOK[prop].search(ln):
                excl_pairs += 1
                excl_lines.add((p, i))
                excl_files.add(p)
n_vi = 0
vi_per_file = {}
n_vi_raw = 0
# ---- THE ONE EXEMPTION MECHANISM THIS LIMB HAS, AND ITS DISCIPLINE -------
#
# Cycle-9 re-review, LOW: ship_other is read RAW, which is right -- for an
# unknown extension there is no comment syntax that may be ASSUMED -- but it
# means a PLAUSIBLE SHIPPED ASSET fails with no way to say so. A translator
# comment in a .po, or a comment in a qmldir, that merely NAMES a reacting
# property takes the whole gate to exit 1, and the only remedy on offer was
# "a revision naming the line", i.e. editing the rule.
#
# So there is a mechanism, and it is deliberately narrow:
#   * it applies ONLY to ship_other -- never to a .qml or a .js, where the
#     text is executed and the bar must stay flat;
#   * an entry is (relative path, property) AND A REASON, and an entry with
#     no reason is a FAIL, exactly as FR-27's exception list works;
#   * an entry that matches NOTHING on a run is a FAIL, so a stale exemption
#     cannot sit here after the file it was written for has gone;
#   * the number of entries is printed on every run, green or red.
# EMPTY TODAY, and that is the measurement: ship_other has zero members on
# this tree, so nothing has been exempted and the table exists so that the
# first legitimate case does not arrive as a choice between a false FAIL and
# a weakened rule.
VI_RAW_EXEMPT_DECL = [
    # ("translations/x.po", "preventStealing", "why this text is not a write"),
]
VI_RAW_EXEMPT = set()
for _e in VI_RAW_EXEMPT_DECL:
    if len(_e) != 3 or not str(_e[2]).strip():
        fail("NG-79/AC-15.42 limb (vi): a VI_RAW_EXEMPT entry carries no reason: %r. An exemption "
             "without a reason is a FAIL -- that is the same rule FR-27's exception list runs on."
             % (_e,))
        continue
    VI_RAW_EXEMPT.add((_e[0], _e[1]))
vi_exempt_used = set()
for p in exec_corpus + ship_other:
    # Comment-blanked, STRINGS INTACT -- the same fail-closed reading limb (i)
    # uses, and for the same reason: `Binding { property: "preventStealing" }`
    # is an evasion and dead text is something a human should look at.
    # ship_other is read RAW: for an unknown extension there is no comment
    # syntax that may be assumed, and assuming one is how text gets hidden
    # from a prohibition rule. Raw errs CLOSED -- at worst a reacting token
    # inside what is really a comment in some other language FAILS, and that
    # is admitted the same way every other false positive of this limb is,
    # by a revision naming the line.
    if p in ship_other:
        n_vi_raw += 1
        bc = read(p)
    else:
        bc = blank_comments(read(p))
    c = 0
    binary = "\0" in bc
    for i, ln in enumerate(bc.split("\n"), 1):
        for prop in sorted(react):
            if not REACT_TOK[prop].search(ln):
                continue
            if (relc(p), prop) in VI_RAW_EXEMPT:
                vi_exempt_used.add((relc(p), prop))
                continue
            c += 1
            n_vi += 1
            fail("NG-79/AC-15.42 limb (vi) DELEGATION: %s:%d contains the token `%s`, a member of the\n"
                 "      REACTING SET derived from Silica's own source on this run (%s). `%s` is a plain\n"
                 "      PUBLIC property, so the application names nothing private -- SILICA then performs\n"
                 "      the private act on the application's behalf, from its own file, ending the\n"
                 "      screen-edge DragFilter on that item. The hazard travels by DELEGATION, not by\n"
                 "      reach, which is why limbs (i)-(iv) are not engaged by this spelling.\n"
                 "      The rule is FLAT ON PURPOSE -- it is not type-aware, because a type-aware form\n"
                 "      needs the transitive component resolution T-Q40 descoped and MIT-QML-20/G3 bar\n"
                 "      from citation. If this write is genuinely on a NON-Silica object it is the one\n"
                 "      false positive this limb accepts knowingly, and it is admitted by a revision that\n"
                 "      NAMES THIS LINE -- not by widening the rule, and for a file that is not\n"
                 "      .qml or .js by an entry in VI_RAW_EXEMPT above, which requires a reason and\n"
                 "      fails if it ever stops matching.\n"
                 "      at: %s"
                 % (relc(p), i, prop, " ".join(react[prop]), prop,
                    ("<BINARY FILE: it contains NUL bytes, so \"line %d\" is an artefact of "
                     "decoding it as text, not a line the file has. The match is at character "
                     "offset %d of the replacement-decoded text -- open it with a hex viewer.>"
                     % (i, sum(len(x) + 1 for x in bc.split("\n")[:i - 1]))
                     ) if binary else ln.strip()))
    vi_per_file[p] = c

# ---- NG-67: THE RECORDED DEMONSTRATIONS FOR (iv) AND (vi) ----------------
#
# PERFORMED IS NOT RECORDED. Neither limb is citable until it has been SHOWN
# RED, and a demonstration nobody wrote down cannot be re-run by the next
# reader and is indistinguishable from one that never happened. Both were run
# with BUG27_TREE=<dir> against a `cp -a` copy of qml/ under $TMPDIR -- never
# the real tree -- and MIT-QML-13(d) mandates the TWO-LINE FORM as well,
# because reading a file as independent lines is itself a preprocessing
# assumption and a QML STATEMENT does not respect it. Four injections, plus the
# clean baseline, each recorded in the before/after form:
#
# EVERY injection went into qml/components/AttributionLabel.qml -- the import
# after :3, the binding after `id: root` (:84) -- because that is the file the
# fifth spelling was found on. Command form, run one at a time:
#     cp -a qml "$TMPDIR/<case>/qml" ; <inject> ;
#     BUG27_TREE="$TMPDIR/<case>/qml" bash tools/check-qml-baseline.sh ; echo exit=$?
#
#   CLEAN BASELINE -- real tree, 2026-09-17, exit=0:
#     note: NG-79/AC-15.42 limb (iv) -- import occurrences in the corpus: 0 (expected 0)
#     note: NG-79/AC-15.42 limb (vi) -- reacting-token occurrences in the corpus: 0 (expected 0)
#
#   SPELLING 2, ONE LINE -- `import Sailfish.Silica.private 1.0` + `DragFilter.screenMargin: 0`
#     before: note: NG-79/AC-15.42 limb (iv) -- import occurrences in the corpus: 0 (expected 0)
#     after:  FAIL: NG-79/AC-15.42 limb (iv): qml/components/AttributionLabel.qml:4 IMPORTS
#             `Sailfish.Silica.private`, a module URI Silica publishes PRIVATELY
#             ... at: import Sailfish.Silica.private 1.0
#             note: ... limb (iv) -- import occurrences in the corpus: 1 (expected 0)   exit=1
#
#   SPELLING 2, TWO LINES -- same import, use split as `DragFilter.screenMargin:` / `0`
#     before: note: NG-79/AC-15.42 limb (iv) -- import occurrences in the corpus: 0 (expected 0)
#     after:  FAIL: NG-79/AC-15.42 limb (iv): qml/components/AttributionLabel.qml:4 IMPORTS
#             `Sailfish.Silica.private`, a module URI Silica publishes PRIVATELY
#             ... at: import Sailfish.Silica.private 1.0
#             note: ... limb (iv) -- import occurrences in the corpus: 1 (expected 0)   exit=1
#     (IDENTICAL to the one-line run, and that is the point: the limb keys on
#      THE ONE ENABLING LINE, so splitting the USE across two lines cannot move
#      it. MIT-QML-13(d) is satisfied by DEMONSTRATION, not by assertion.)
#
#   SPELLING 5, ONE LINE -- `preventStealing: true`
#     before: note: NG-79/AC-15.42 limb (vi) -- reacting-token occurrences in the corpus: 0 (expected 0)
#     after:  FAIL: NG-79/AC-15.42 limb (vi) DELEGATION: qml/components/AttributionLabel.qml:85
#             contains the token `preventStealing`, a member of the REACTING SET derived from
#             Silica's own source on this run ... at: preventStealing: true
#             note: ... limb (vi) -- reacting-token occurrences in the corpus: 1 (expected 0)  exit=1
#
#   SPELLING 5, TWO LINES -- `preventStealing:` / `true`
#     before: note: NG-79/AC-15.42 limb (vi) -- reacting-token occurrences in the corpus: 0 (expected 0)
#     after:  FAIL: NG-79/AC-15.42 limb (vi) DELEGATION: qml/components/AttributionLabel.qml:85
#             contains the token `preventStealing`, a member of the REACTING SET derived from
#             Silica's own source on this run ... at: preventStealing:
#             note: ... limb (vi) -- reacting-token occurrences in the corpus: 1 (expected 0)  exit=1
#     (same locator, same count, only the echoed `at:` text is shorter -- a FLAT
#      token bar is line-shape-independent BY CONSTRUCTION, which is the second
#      reason not to make it type-aware.)
#
# EACH SPELLING WAS DEMONSTRATED SEPARATELY, and they do not discharge one
# another: spelling 2 leaves limb (vi)'s count at 0 and spelling 5 leaves limb
# (iv)'s count at 0, which is exactly the "two different predicates" claim
# §7.21.1⑦ makes, measured rather than asserted.
#
# ---- CYCLE 9 STAGE-5 REPAIR PASS: FIVE MORE, ALL RECORDED RED ----------
#
# Same discipline, same command form, one at a time, 2026-09-17. The first
# three are H1 (the corpus was `*.qml`, the property was `qml/`); the fourth is
# M1 (the stripper was defeated); the fifth is M2 (the exclusion set was a note
# and not a pin). NONE of the five could fail before this pass, which is the
# whole reason they are here.
#
#   H1-a  A .js THAT WRITES THE REACTING TOKEN -- review's own falsifier.
#         new file qml/components/grab.js:
#             .pragma library
#             function grab(item) { item.preventStealing = true }
#         before (enforced over *.qml): exit=0, limb (vi) count 0 (expected 0)
#         after:  FAIL: ... limb (vi) DELEGATION: qml/components/grab.js:4 contains
#                 the token `preventStealing` ...
#                 qml/components/grab.js   import(iv):0   token(vi):1
#                 23 of 24 shipped file(s) at zero in BOTH columns       exit=1
#
#   H1-b  A SHIPPED FILE THAT IS NEITHER -- the raw-read half, which is what
#         makes the corpus need no extension allowlist.
#         new file qml/components/notes.txt holding the token on line 2:
#         after:  FAIL: ... limb (vi) DELEGATION: qml/components/notes.txt:2 ...
#                 qml/components/notes.txt  import(iv):n/a token(vi):1     exit=1
#
#   H1-c  LIMB (iv)'s TWIN, found while fixing H1: the .js `.import` spelling.
#         new file qml/components/reach.js:
#             .pragma library
#             .import Sailfish.Silica.private 1.0 as P
#             function narrow(item) { P.DragFilter.screenMargin = 0 }
#         after:  FAIL: ... limb (iv): qml/components/reach.js:2 IMPORTS
#                 `Sailfish.Silica.private` ...
#                 note: ... limb (iv) -- import occurrences in the corpus: 1   exit=1
#
#   M1    THE LIVE EVASION -- a `//` inside a regex CHARACTER CLASS, which the
#         pre-cycle-9 stripper read as a line comment and blanked the rest of
#         the line with. Injected after `id: root` in AttributionLabel.qml:
#             property string ev: String(text).replace(/[//]/g, "") ; root.preventStealing = true
#         before: the PRE-FIX blank_comments() returns
#                   `    property string ev: String(text).replace(/[` + spaces
#                 -- the token is GONE, so limb (vi) counted 0 and exit=0.
#         after:  FAIL: ... limb (vi) DELEGATION: qml/components/AttributionLabel.qml:85
#                 contains the token `preventStealing` ...                exit=1
#         AND THE SAME DEFECT RAN IN THE DERIVATION DIRECTION, one character
#         wide, which is the half that was latent rather than live. Probe:
#             onWedgeChanged: { var a = s.replace(/X/g, "") ; item.DragFilter.end() }
#         pre-fix, X = `x`  -> handler at depth 1, body holds DragFilter -> ENFORCED
#         pre-fix, X = `"`  -> the quote opens string state, blank_strings blanks
#                              the rest of the line, the body loses `DragFilter`
#                              and the handler DOES NOT ENTER THE SET AT ALL.
#         post-fix both readings are ENFORCED (depth 1, body intact), and the
#         transform is still byte- and line-preserving on the probe.
#
#   M2    THE EXCLUSION PIN. Run against a `cp -a` copy of the sysroot under
#         $TMPDIR with SDK_QML=<copy> -- never the real sysroot -- with ONE
#         character class of edit, `onXChanged:` -> `onWedgeChanged:` at
#         private/SliderBase.qml:221, which moves one excluded handler's
#         IDENTITY without moving its depth:
#         before: the exclusion arrived inside a `note:` on a green run.
#         after:  FAIL: ... the set of handlers EXCLUDED by the root-block
#                 (depth 1) restriction has CHANGED.
#                 ADDED (an exclusion nobody has read): private/SliderBase.qml wedge
#                 GONE (now ENFORCED ...):              private/SliderBase.qml x
#                                                                          exit=1
#         ONE edit, BOTH directions reported, which is the point: a removal is
#         a widening of a flat token bar and must not arrive quietly either.

# ---- MIT-QML-17(b): THE DIFFERENTIAL AGAINST THE TWO REPLACED RULES ------
#
# The two file-scoped rules this section REPLACES were:
#   MIT-QML-06/FR-16   -- `\._[a-zA-Z]` in qml/components/EmptyState.qml
#   MIT-QML-07(b)      -- `\._[a-z]`    in qml/pages/MapPage.qml
# They are DELETED at their sites, not left beside their replacement. But the
# three limbs are NOT A STRICT SUPERSET of them: a dotted read of an
# APP-DECLARED _ member from another object FAILED under the old pattern in
# those two files and PASSES under the new rule. RULING 11 C1 calls that a
# scope CORRECTION -- ADR-010/NG-79's subject is SILICA privates -- but it is
# a change, so the delta is MEASURED file by file on every run and STATED as
# zero rather than assumed. A non-zero delta is a FAIL: it means something now
# passes that used to fail, and whoever caused it must say so out loud.
# This is a PIN ON THE DIFFERENTIAL, not a reinstatement of the old rules.
LEGACY = (("qml/components/EmptyState.qml", r'\._[a-zA-Z]', "MIT-QML-06/FR-16"),
          ("qml/pages/MapPage.qml", r'\._[a-z]', "MIT-QML-07(b)"))
diff_rows = []
for (relpath, pat, name) in LEGACY:
    # Resolved INSIDE the corpus root, not beside it, so a demonstration run
    # with BUG27_TREE=<dir> measures the differential over the tree it was
    # pointed at rather than silently finding nothing.
    p = os.path.join(tree, relpath[len("qml/"):])
    if not os.path.isfile(p):
        diff_rows.append((relpath, name, None, None, []))
        fail("MIT-QML-17(b)/RULING 11 C1: %s is absent from the corpus, so the differential against the\n"
             "      replaced rule %s CANNOT BE COMPUTED. The two file-scoped rules this section replaced\n"
             "      were deleted on the strength of a measured, zero differential; a differential that\n"
             "      cannot be measured is not a zero one, and a gate that passes because it could not\n"
             "      find its own subject is the vacuous pass this whole section refuses."
             % (relpath, name))
        continue
    bc = blank_comments(read(p))
    here = app_decl.get(p, declared_names(bc))
    legacy_lines, new_lines = set(), set()
    for i, ln in enumerate(bc.split("\n"), 1):
        if re.search(pat, ln):
            legacy_lines.add(i)
        if any(m.group(1) in sil_priv and m.group(1) not in here for m in TOK_RE.finditer(ln)):
            new_lines.add(i)
        bm = BIND_RE.match(ln)
        if bm and bm.group(1) not in here:
            new_lines.add(i)
    onlylegacy = sorted(legacy_lines - new_lines)
    diff_rows.append((relpath, name, len(legacy_lines), len(new_lines), onlylegacy))
    if onlylegacy:
        fail("MIT-QML-17(b)/RULING 11 C1: the DIFFERENTIAL against the replaced rule %s is NON-ZERO.\n"
             "      %s line(s) %s matched the replaced pattern `%s` and match NONE of the three new\n"
             "      limbs. RULING 11 C1 records the expectation as ZERO on this tree. This is the class\n"
             "      it names -- a dotted read of an APP-DECLARED _ member -- and it is a deliberate scope\n"
             "      correction, not a regression; but it was stated as zero, so it must be re-stated\n"
             "      deliberately, in one visible line, with a reason, before it is accepted."
             % (name, relpath, ", ".join(str(x) for x in onlylegacy), pat))

# ======================================================================
# OUTPUT -- an instrument that cannot say what it measured has not measured
# anything a third party can check.
# ======================================================================
for m in findings:
    print("FAIL: " + m)

print("note: FR-46/ADR-046 -- corpus DERIVED: %d .qml file(s) under %s (RULING 11 C2: a corpus of length 0 is a FAIL)"
      % (len(corpus), tree))
print("note: NG-79/AC-15.42 -- the SHIPPED set under that directory, derived from the SAME walk because")
print("      `sailfishapp.prf:41` is `qml.files = qml` and deploys it wholesale (cycle-9 H1): %d .qml +"
      % len(corpus))
print("      %d .js (both read through the stripper by limbs (i),(ii),(iv),(vi)) + %d other file(s) (read"
      % (len(js_corpus), len(ship_other)))
print("      RAW by limb (vi) only). The three lists are disjoint and their union is the walk, so")
print("      widening needs no extension allowlist to fall behind.")
print("note: FR-46/ADR-046 -- sysroot READ: %d Silica .qml file(s) under %s"
      % (len(sys_files), os.path.relpath(sil_root, sdk_qml)))
print("note: FR-46/ADR-046 -- DERIVED touch floors, per type and per axis (read from the sysroot, never written down here):")
print("        %-24s %-20s %-20s %-20s" % ("type", "height", "width", "contentHeight"))
for t in inst_types:
    f = FLOOR[t]
    if any(f.values()):
        print("        %-24s %-20s %-20s %-20s" % (
            t,
            ("Theme." + f["height"]) if f["height"] else "-",
            ("Theme." + f["width"]) if f["width"] else "-",
            ("Theme." + f["contentHeight"]) if f["contentHeight"] else "-"))
        for axis in ("height", "width", "contentHeight"):
            if f[axis]:
                print("            %-13s <- %s" % (axis, PROV[t][axis]))
unconstrained = [t for t in inst_types if not any(FLOOR[t].values())]
print("note: FR-46/ADR-046 -- UNCONSTRAINED types, PRINTED rather than silently skipped (%d): %s"
      % (len(unconstrained), " ".join(unconstrained) or "(none)"))
print("note: FR-46/ADR-046 -- census: %d instantiation(s) of the %d type(s) in the derived table; %d of the"
      % (n_inst_table, len(inst_types), n_inst_floor))
print("      %d type(s) that carry a floor (%s); %d size binding(s) checked on %d block site(s)"
      % (len(FLOORSET), " ".join(FLOORSET), len(checked), len(blocksites)))
print("      CONVICTED %d; exonerated %d (axis has no derivable floor) + %d (bare unit >= floor) + %d (Math.max(Theme.* >= floor) + %d (contentHeight >= floor); %d of the exonerations are visible-guarded"
      % (len(conv), len(exo["nofloor"]), len(exo["bare"]), len(exo["max"]), len(exo["ch"]), n_visguard))
for k, label in (("nofloor", "no derivable floor on that axis"),
                 ("bare", "bare unit >= floor"),
                 ("max", "Math.max(Theme.* >= floor"),
                 ("ch", "contentHeight >= floor")):
    for e in exo[k]:
        print("        exonerated [%s]: %s" % (label, e))
print("note: NG-79/AC-15.42 -- Silica-private NAME SET derived: %d distinct _-prefixed member(s) declared by %d sysroot file(s)"
      % (len(sil_priv), len(sys_files)))
print("      this app declares %d; names in BOTH: %d (%s)"
      % (len(app_names), len(collide), " ".join(collide) or "none"))
print("      limb (i) name-set hits: %d · limb (ii) binding hits: %d · limb (iii) shadow hits: %d"
      % (n_i, n_ii, n_iii))
print("      declared-here exemption EXERCISED %d time(s) (C3: pinned >= 1): %s"
      % (n_exempt, " ".join(exempt_sites) or "(none)"))
print("      the NAIVE widening -- the replaced MapPage pattern `\\._[a-z]` applied tree-wide -- would match")
print("      %d line(s) here, ALL of them correct uses of the app's OWN _ members. That number is why this"
      % naive_hits)
print("      rule is a derived name set with a declared-here limb and not a pattern.")
print("note: NG-79/AC-15.42 limb (iv) -- Silica PRIVATE-MODULE URI set DERIVED: %d URI(s) -- %s"
      % (len(priv_uris), " ".join(sorted(priv_uris)) or "(none)"))
print("      sources: plugins.qmltypes exports %d public (%s) + %d non-public; `private` director(ies): %d"
      % (n_exp_pub, mod_uri, n_exp_priv, n_priv_dirs))
print("      holding %d .qml file(s); qmldir `internal` line(s): %d. A DERIVED SET OF LENGTH 0 IS A FAIL."
      % (n_priv_qml, n_internal))
print("note: NG-79/AC-15.42 limb (iv) -- import occurrences in the corpus: %d (expected 0)" % n_iv)
print("note: NG-79/AC-15.42 limb (vi) -- DELEGATION: %d of %d sysroot Silica .qml file(s) carry a `DragFilter` token"
      % (n_drag_files, len(sys_files)))
print("      REACTING SET derived from Silica's own source (%d; a set of length 0 is a FAIL): %s"
      % (len(react), " ".join(sorted(react)) or "(none)"))
for prop in sorted(react):
    print("        %-22s <- %s" % (prop, " ".join(react[prop])))
print("      handlers EXCLUDED as not on the file's own root block (%d, and the MULTISET IS PINNED -- a change"
      % len(react_excl))
print("      in either direction is a FAIL, not a note): %s" % ("; ".join(react_excl) or "(none)"))
print("      what that restriction COSTS, measured on this run in the unit the enforcement loop emits:")
print("        lifting it would add {%s} to the reacting set and fire %d (line,property) PAIR(S) on %d"
      % (" ".join(excl_props) or "-", excl_pairs, len(excl_lines)))
print("        distinct line(s) across %d of the %d shipped file(s) -- all of them ordinary QML uses of"
      % (len(excl_files), len(exec_corpus) + len(ship_other)))
print("        `active`/`x` on the application's own objects. A raw grep over the same tree reports a")
print("        DIFFERENT and larger number; this one is the instrument's.")
_vi_stale = sorted(VI_RAW_EXEMPT - vi_exempt_used)
if _vi_stale:
    fail("NG-79/AC-15.42 limb (vi): %d VI_RAW_EXEMPT entr(y/ies) matched NOTHING on this run: %s.\n"
         "      A stale exemption is an exemption nobody can check, and it is the shape that turns an\n"
         "      exception list into a place things go to be forgotten. Remove it in the same change\n"
         "      that removed what it was written for."
         % (len(_vi_stale), ", ".join("%s %s" % t for t in _vi_stale)))
print("note: NG-79/AC-15.42 limb (vi) -- reacting-token occurrences in the corpus: %d (expected 0);"
      " %d raw-read shipped file(s); %d declared exemption(s), %d of them matched on this run"
      % (n_vi, n_vi_raw, len(VI_RAW_EXEMPT), len(vi_exempt_used)))
print("note: NG-79/AC-15.42 limbs (iv)+(vi) -- PER-FILE occurrence differential, STATED and not assumed")
print("      (every corpus file listed; expected ZERO in both columns on every one of them):")
for p in exec_corpus + ship_other:
    print("        %-46s import(iv):%-3s token(vi):%d"
          % (relc(p),
             iv_per_file[p] if p in iv_per_file else "n/a",
             vi_per_file[p]))
print("      %d of %d shipped file(s) at zero in BOTH columns (%d .qml + %d .js read through the"
      % (sum(1 for p in exec_corpus + ship_other
             if iv_per_file.get(p, 0) == 0 and vi_per_file[p] == 0),
         len(exec_corpus) + len(ship_other), len(corpus), len(js_corpus)))
print("      stripper, %d other shipped file(s) read RAW by limb (vi) only -- `import(iv):n/a` marks those)"
      % len(ship_other))
print("note: MIT-QML-17(b) -- DIFFERENTIAL against the two REPLACED file-scoped rules (expected zero, RULING 11 C1):")
for (relpath, name, nl, nn, onlylegacy) in diff_rows:
    if nl is None:
        print("        %-34s %-18s file not present in this corpus" % (relpath, name))
    else:
        print("        %-34s %-18s replaced rule matched %d line(s); the three limbs match %d; legacy-only: %s"
              % (relpath, name, nl, nn, ", ".join(str(x) for x in onlylegacy) or "0"))

sys.exit(1 if findings else 0)
BUG27PY
)"

if ! python3 -c "$bug27_py" "$root" "$SDK_QML" "$bug27_tree"; then
  fail=1
fi

# ---- CHANGE-SET ROW 28: THE BUG-27 RE-DERIVATIONS (AC-15.41, NG-82) -----
#
# THIS IS A RE-DERIVATION, NOT A READING OF A GREEN GATE, and it is recorded
# as one because T-Q40 and T-Q41 are OPEN. The rules above already assert
# these properties; what this block does is recompute the NUMBERS from the
# FR-27 instantiation graph and from MapPage.qml on disk, and PRINT them, so
# that "BUG-27 moved nothing on the map surface" is a measurement a third
# party can check rather than an inference from an exit code.
#
# WHAT AC-15.41 ACTUALLY CLAIMS, stated precisely so this block is not read as
# claiming more: MapPage.qml is byte-unchanged BY BUG-27. It is NOT byte-
# unchanged this cycle -- it carries one edit from an unrelated work item --
# so NO HASH IS ASSERTED HERE and none should be. What is asserted is that the
# four properties BUG-27 could conceivably have moved have not moved:
#
#   MIT-QML-07(a)  the z: set is exactly {1,2,3}, one each, and the 3 is the
#                  AttributionLabel's. ADR-043's split declares NO z inside
#                  AttributionLabel.qml -- stacking in that file is
#                  declaration order -- so this set must be untouched.
#   MIT-QML-07(c)  'bottom: parent.bottom' appears EXACTLY 2 times. The split
#                  is on the HEIGHT AXIS ONLY: L4-paint and L4-input share
#                  their bottom edge, their left edge and their width, so no
#                  bottom-edge anchor was added or moved, here or anywhere.
#   MIT-QML-07(d)  the AttributionLabel block binds neither visible nor
#                  opacity (AC-4.6/AC-8.1: permanently visible, never
#                  dismissible). The fix adds neither.
#
#                  AND THE HALF THIS CHECK CANNOT SEE, WRITTEN DOWN RATHER
#                  THAN LEFT TO A GREEN RESULT (MIT-QML-07(i), cycle 8).
#                  Clause (d) reads "AttributionLabel's visible / opacity /
#                  HEIGHT / WIDTH are not bound to any state". THIS CYCLE
#                  BINDS height. The check below cannot see that, because it
#                  reads MapPage.qml's CALL-SITE block for visible:/opacity:
#                  and the height binding lives in AttributionLabel.qml -- so
#                  a green result here would imply the clause is untouched
#                  when it is not. It is AMENDED, not broken: the height is
#                  bound to NAMED THEME GEOMETRY AND A TEXT METRIC
#                  (Math.max(Theme.itemSizeSmall, label.implicitHeight +
#                  Theme.paddingSmall)) and to NO STATE -- not busy, count,
#                  centreMode, tilesOffline or page status -- and the
#                  Math.max floor gives the badge a POSITIVE LOWER BOUND for
#                  the first time, which STRENGTHENS (d) against a collapse
#                  to zero rather than weakening it. width is byte-unchanged
#                  (Delta w = 0). The shape of that binding is not taken on
#                  trust either: MIT-QML-19's normal form above reads it and
#                  exonerates it BY SHAPE -- as a WHOLE-BINDING Math.max, the
#                  call spanning the entire right-hand side, not merely one
#                  CONTAINING that token -- and would convict any rebinding
#                  that ranked below the derived floor, a scaled-down
#                  `Math.max(...) * 0.3` among them. (What it still does not
#                  read is the second argument; see :5858-5862.)
#   MIT-QML-15(c)  both halves: the AttributionLabel's z is the MAXIMUM
#                  explicit z in the file AND the last z: binding in the file
#                  falls inside its block. CON-04 is a legal release blocker
#                  and it is the z ORDERING that protects it, not geometry.
#   MIT-QML-12     the map surface's derived closure carries exactly one
#                  MouseArea, at qml/components/MapMarkerLayer.qml. NG-82:
#                  BUG-27 adds NO MouseArea -- the BackgroundItem already IS
#                  the input region and the fix resizes IT.
echo "== BUG-27 row 28: re-derivations over the map surface (AC-15.41, NG-82) =="
r28_mp="$qml/pages/MapPage.qml"
if [ ! -f "$r28_mp" ]; then
  echo "FAIL: BUG-27 row 28 -- $r28_mp is missing; all four re-derivations would be vacuous."
  fail=1
else
  r28_out="$(strip_comments "$r28_mp" | awk '
    BEGIN { att_start = 0; att_end = 0; depth = 0; inatt = 0; nbottom = 0; lastz = 0; nz = 0 }
    {
      line = $0
      if (!inatt && att_start == 0 && line ~ /(^|[^A-Za-z0-9_])AttributionLabel[[:space:]]*[{]/) {
        inatt = 1; att_start = NR; depth = 0
      }
      if (line ~ /bottom:[[:space:]]*parent\.bottom/) nbottom++
      if (line ~ /^[[:space:]]*z[[:space:]]*:/) {
        v = line; sub(/^[[:space:]]*z[[:space:]]*:[[:space:]]*/, "", v); sub(/[[:space:]]*$/, "", v)
        zvals[++nz] = v; lastz = NR
      }
      if (inatt) {
        if (line ~ /^[[:space:]]*(visible|opacity)[[:space:]]*:/) natt_cond++
        if (line ~ /^[[:space:]]*z[[:space:]]*:/) { attz = line; sub(/^[[:space:]]*z[[:space:]]*:[[:space:]]*/, "", attz); sub(/[[:space:]]*$/, "", attz) }
        n = gsub(/\{/, "{"); m = gsub(/\}/, "}")
        depth += n - m
        if (depth <= 0) { inatt = 0; att_end = NR }
      }
    }
    END {
      s = ""
      for (i = 1; i <= nz; i++) s = s (i > 1 ? " " : "") zvals[i]
      printf "NZ %d\nZVALS %s\nATTZ %s\nLASTZ %d\nATTSTART %d\nATTEND %d\nNBOTTOM %d\nNATTCOND %d\n",
             nz, s, (attz == "" ? "-" : attz), lastz, att_start, att_end, nbottom, natt_cond + 0
    }')"
  r28_zsorted="$(printf '%s\n' "$r28_out" | sed -n 's/^ZVALS //p' | tr ' ' '\n' | grep . | LC_ALL=C sort | tr '\n' ' ' | sed 's/ *$//')"
  r28_attz="$(printf '%s\n' "$r28_out" | sed -n 's/^ATTZ //p')"
  r28_lastz="$(printf '%s\n' "$r28_out" | sed -n 's/^LASTZ //p')"
  r28_start="$(printf '%s\n' "$r28_out" | sed -n 's/^ATTSTART //p')"
  r28_end="$(printf '%s\n' "$r28_out" | sed -n 's/^ATTEND //p')"
  r28_nbottom="$(printf '%s\n' "$r28_out" | sed -n 's/^NBOTTOM //p')"
  r28_ncond="$(printf '%s\n' "$r28_out" | sed -n 's/^NATTCOND //p')"
  r28_zmax="$(printf '%s\n' "$r28_out" | sed -n 's/^ZVALS //p' | tr ' ' '\n' | grep -E '^-?[0-9]+$' | LC_ALL=C sort -n | tail -1)"
  if [ "$r28_zsorted" != "1 2 3" ]; then
    echo "FAIL: BUG-27 row 28 / MIT-QML-07(a) RE-DERIVED -- MapPage.qml's z: set is {$r28_zsorted}, not {1 2 3}."
    echo "      ADR-043 declares NO z inside AttributionLabel.qml (stacking there is declaration order),"
    echo "      so BUG-27 cannot have moved this set. Something else did."
    fail=1
  fi
  if [ "$r28_attz" != "3" ] || [ "$r28_attz" != "$r28_zmax" ]; then
    echo "FAIL: BUG-27 row 28 / MIT-QML-07(a)+MIT-QML-15(c) RE-DERIVED -- the AttributionLabel block's z is"
    echo "      '$r28_attz'; it must be 3 and it must be the maximum explicit z in the file (max seen: '$r28_zmax')."
    fail=1
  fi
  if [ "$r28_start" = "0" ] || [ "$r28_end" = "0" ] || [ "$r28_lastz" -lt "$r28_start" ] || [ "$r28_lastz" -gt "$r28_end" ]; then
    echo "FAIL: BUG-27 row 28 / MIT-QML-15(c) HALF 1 RE-DERIVED -- the LAST z: binding in MapPage.qml is at"
    echo "      line $r28_lastz, which is outside the AttributionLabel block (lines $r28_start-$r28_end). A later sibling"
    echo "      that ties the badge's z wins on declaration order and COVERS IT; CON-04/ODbL is a legal"
    echo "      release blocker and this ordering is what protects it."
    fail=1
  fi
  if [ "$r28_nbottom" != "2" ]; then
    echo "FAIL: BUG-27 row 28 / MIT-QML-07(c) RE-DERIVED -- 'bottom: parent.bottom' appears $r28_nbottom time(s) in"
    echo "      MapPage.qml; exactly 2 required (MapControls right, AttributionLabel left). ADR-043's split is"
    echo "      on the HEIGHT AXIS ONLY -- L4-paint and L4-input share their bottom edge, their left edge AND"
    echo "      their width -- so BUG-27 adds, moves and removes no bottom-edge anchor."
    fail=1
  fi
  if [ "$r28_ncond" != "0" ]; then
    echo "FAIL: BUG-27 row 28 / MIT-QML-07(d) RE-DERIVED -- the AttributionLabel block in MapPage.qml binds"
    echo "      visible/opacity ($r28_ncond line(s)). AC-4.6/AC-8.1: permanently visible, never dismissible."
    fail=1
  fi
  if [ "$fail" -eq 0 ]; then
    echo "  note: BUG-27 row 28 RE-DERIVED from qml/pages/MapPage.qml on disk (NOT read off the green gates"
    echo "        above; T-Q40/T-Q41 are open): z set {$r28_zsorted}, AttributionLabel z=$r28_attz = max z=$r28_zmax,"
    echo "        last z: at line $r28_lastz inside the AttributionLabel block (lines $r28_start-$r28_end),"
    echo "        'bottom: parent.bottom' count=$r28_nbottom (exactly 2 required), visible/opacity in that block=$r28_ncond."
    echo "        NO byte-identity is asserted: MapPage.qml carries one edit from an unrelated cycle-8 work"
    echo "        item, and AC-15.41's claim is byte-unchanged BY BUG-27, which is what these four numbers say."
  fi
fi

# MIT-QML-12 / NG-82, re-derived from the FR-27 instantiation graph rather
# than re-read from the block above: no MouseArea was added by BUG-27, and the
# map surface's single permitted MouseArea is still MapMarkerLayer's.
r28_expect="qml/components/MapMarkerLayer.qml=1"
if [ ! -s "$fr27_edges" ]; then
  echo "FAIL: BUG-27 row 28 / NG-82 -- the FR-27 gate produced no edge output, so the map surface's"
  echo "      reachable set cannot be re-derived. An unresolvable closure is a FAIL, never a skip."
  fail=1
else
  r28_cl="$(awk -F'\t' '$1=="FCLOSURE" && $2=="qml/pages/MapPage.qml" { print $3 }' "$fr27_edges")"
  r28_n="$(printf '%s\n' "$r28_cl" | tr ' ' '\n' | grep -c . || true)"
  if [ "$r28_n" -lt 2 ]; then
    echo "FAIL: BUG-27 row 28 / NG-82 -- the re-derived closure of qml/pages/MapPage.qml is $r28_n file(s);"
    echo "      a surface that instantiates nothing means the FR-27 graph has drifted to empty and NG-82"
    echo "      would be asserted over one file. Derived set: ${r28_cl:-(none)}"
    fail=1
  else
    r28_found=""
    for r28_rel in $r28_cl; do
      if [ ! -r "$root/$r28_rel" ]; then
        echo "FAIL: BUG-27 row 28 / NG-82 -- $r28_rel is in the re-derived closure but cannot be read."
        fail=1
        continue
      fi
      r28_c="$(strip_comments "$root/$r28_rel" | grep -cE '(^|[^A-Za-z0-9_])MouseArea[[:space:]]*[{]' || true)"
      [ "$r28_c" -gt 0 ] && r28_found="$r28_found $r28_rel=$r28_c"
    done
    r28_found="${r28_found# }"
    if [ "$r28_found" != "$r28_expect" ]; then
      echo "FAIL: BUG-27 row 28 / NG-82 / MIT-QML-12 RE-DERIVED -- the map surface's MouseArea set is not the"
      echo "      stated one. BUG-27 adds NO MouseArea: MapMarkerLayer's pattern (a small painted thing beside"
      echo "      a larger transparent MouseArea) is NOT AVAILABLE here, because the BackgroundItem already IS"
      echo "      the input region and the fix resizes IT. Required: $r28_expect"
      echo "      Found:    ${r28_found:-(none)}"
      echo "      Re-derived closure ($r28_n file(s)): $r28_cl"
      fail=1
    elif [ "$fail" -eq 0 ]; then
      echo "  note: BUG-27 row 28 / NG-82 RE-DERIVED -- MouseArea census recomputed over the FR-27-derived"
      echo "        closure of qml/pages/MapPage.qml ($r28_n file(s)): $r28_found. BUG-27 added none."
    fi
  fi
fi
unset r28_mp r28_out r28_zsorted r28_attz r28_lastz r28_start r28_end r28_nbottom r28_ncond r28_zmax
unset r28_expect r28_cl r28_n r28_found r28_rel r28_c

if [ "$fail" -eq 0 ]; then
  echo "QML baseline + FR-27/ADR-017 resolvability, MIT-QML-01/-02/-04/-05/-06/-07/-08/-09/-11/-14/-15/-17(b), MIT-POS-01/-03, MIT-POL-05/-09/-10/-15(c), MIT-LOG-03(f), FR-21, FR-22/-23/-24, FR-28/-29, FR-32/-33/-34, FR-46/ADR-046 (touch floor), NG-79/AC-15.42 (Silica privates; clauses (i),(ii),(iii),(iv),(vi) BUILT, (v) the derived changed-handler-name closure NOT BUILT -- owed from cycle 8, out of scope for cycle 9), AC-15.41/NG-82 re-derivations OK -- AND THE BAR, WHICH AC-16.17 REQUIRES TO REACH BOTH BARRED TOKENS AND NOT ONE: NEITHER \`FR-46/ADR-046 (touch floor)\` NOR \`NG-79/AC-15.42\` ON THIS LINE IS CITABLE AS ATTESTATION; G3 and T-Q46 bar both, see THREAT_MODEL.md §7.0"
fi
exit $fail
