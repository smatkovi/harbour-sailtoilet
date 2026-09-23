#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "OverpassParser.h"
#include "support/TestWiring.h"

// The parser is the app's main untrusted-input boundary. Its key job is to
// stop the silent failure: QJsonValue::toDouble()/toString() return 0.0/""
// for a value of the wrong type, so `"lat": "52.5"` would become latitude 0
// without an isDouble() guard. Each fixture has a wrong type or shape in
// exactly one place.
class TstOverpassParser : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TST_INSTALL_WIRING_MESSAGE_HANDLER(); }
    // top-level rules
    void emptyBodyIsRejected();
    void truncatedJsonIsRejected();
    void nonObjectRootIsRejected();
    void missingOrNonArrayElementsIsRejected();
    void oversizeBodyIsRejected();
    void moreThan5000ElementsIsRejected();
    void deeplyNestedJsonIsRejectedNotRecursed();
    void remarkRejectsTheWholeBodyEvenOnHttp200();

    // per-element rules
    void validNodeWayAndRelationAreParsed();
    void wayOrRelationWithoutUsableCentreIsDropped();
    void typeConfusionElementsAreDropped();

    // tags
    void allowlistDiscardsEverythingElse();
    void diaperIsReadOnlyWhenChangingTableIsAbsent();
    void tagValuesAreSanitisedAndTruncated();

    // requested-box check
    void elementsOutsideTheRequestedBoxAreDropped();
    void anInvalidBoxDisablesOnlyTheBoxCheck();

private:
    static QByteArray fixture(const QString &name)
    {
        QFile f(QStringLiteral(":/fixtures/fixtures/") + name);
        if (!f.open(QIODevice::ReadOnly)) {
            qWarning("missing fixture: %s", qPrintable(name));
            return QByteArray();
        }
        return f.readAll();
    }
    static BBox berlinBox() { return BBox(52.51, 13.39, 52.53, 13.41); }
    static const ToiletRecord *find(const OverpassParser::ParseResult &r, qint64 id)
    {
        for (int i = 0; i < r.records.size(); ++i) {
            if (r.records.at(i).osmId == id) {
                return &r.records.at(i);
            }
        }
        return nullptr;
    }
};

// ------------------------------------------------------- top-level rules --

void TstOverpassParser::emptyBodyIsRejected()
{
    const OverpassParser::ParseResult r = OverpassParser::parse(QByteArray(), 100, BBox());
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());
    QVERIFY(r.records.isEmpty());
}

void TstOverpassParser::truncatedJsonIsRejected()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("truncated.json")), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("malformed"));
    QVERIFY(r.records.isEmpty());
}

void TstOverpassParser::nonObjectRootIsRejected()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("not_an_object.json")), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("not-an-object"));
    QVERIFY(r.records.isEmpty());
}

void TstOverpassParser::missingOrNonArrayElementsIsRejected()
{
    OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("no_elements.json")), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("no-elements"));

    r = OverpassParser::parse(fixture(QStringLiteral("elements_not_array.json")), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("no-elements"));
}

void TstOverpassParser::oversizeBodyIsRejected()
{
    // HttpRequestGuard caps the wire size already; the parser re-checks
    // because it is reachable from other paths too.
    QByteArray big("{\"elements\":[");
    big.append(QByteArray(int(OverpassParser::maxBodyBytes()) + 16, 'x'));
    big.append("]}");
    QVERIFY(qint64(big.size()) > OverpassParser::maxBodyBytes());

    const OverpassParser::ParseResult r = OverpassParser::parse(big, 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("oversize"));

    // Exactly at the cap it is not the size that rejects it.
    QByteArray atCap("{\"elements\":[]}");
    atCap.append(QByteArray(int(OverpassParser::maxBodyBytes()) - atCap.size(), ' '));
    QCOMPARE(qint64(atCap.size()), OverpassParser::maxBodyBytes());
    const OverpassParser::ParseResult r2 = OverpassParser::parse(atCap, 100, berlinBox());
    QVERIFY(r2.ok);
}

void TstOverpassParser::moreThan5000ElementsIsRejected()
{
    QJsonArray elements;
    for (int i = 0; i < OverpassParser::maxElements(); ++i) {
        QJsonObject e;
        e.insert(QStringLiteral("type"), QStringLiteral("node"));
        e.insert(QStringLiteral("id"), i + 1);
        e.insert(QStringLiteral("lat"), 52.52);
        e.insert(QStringLiteral("lon"), 13.40);
        QJsonObject tags;
        tags.insert(QStringLiteral("amenity"), QStringLiteral("toilets"));
        e.insert(QStringLiteral("tags"), tags);
        elements.append(e);
    }
    QJsonObject root;
    root.insert(QStringLiteral("elements"), elements);

    // 5000 is accepted...
    OverpassParser::ParseResult r = OverpassParser::parse(
        QJsonDocument(root).toJson(QJsonDocument::Compact), 100, berlinBox());
    QVERIFY(r.ok);
    QCOMPARE(r.records.size(), OverpassParser::maxElements());

    // ...5001 rejects the whole body.
    elements.append(elements.first());
    root.insert(QStringLiteral("elements"), elements);
    r = OverpassParser::parse(QJsonDocument(root).toJson(QJsonDocument::Compact), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("too-many-elements"));
    QVERIFY(r.records.isEmpty());
}

void TstOverpassParser::deeplyNestedJsonIsRejectedNotRecursed()
{
    // A 2000-deep array. Qt's JSON parser has its own nesting limit and
    // returns an error; what matters here is that parse() comes back
    // promptly with a rejection instead of blowing the C++ stack.
    const int depth = 2000;
    QByteArray body("{\"elements\":");
    body.append(QByteArray(depth, '['));
    body.append(QByteArray(depth, ']'));
    body.append("}");

    QElapsedTimer timer;
    timer.start();
    const OverpassParser::ParseResult r = OverpassParser::parse(body, 100, berlinBox());
    QVERIFY(timer.elapsed() < 1000);
    // Either the JSON parser refuses the depth, or it parses to an array of
    // one array — which contains no valid element. Both are safe; neither
    // yields a record.
    QVERIFY(r.records.isEmpty());
}

void TstOverpassParser::remarkRejectsTheWholeBodyEvenOnHttp200()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("remark.json")), 100, berlinBox());
    QVERIFY(!r.ok);
    QCOMPARE(r.error, QStringLiteral("remark"));
    // The elements that came with the remark are NOT trusted...
    QVERIFY(r.records.isEmpty());
    // ...and the remark text is not passed on in `error`.
    QVERIFY(!r.error.contains(QStringLiteral("runtime")));
    QVERIFY(!r.error.contains(QStringLiteral("timed out")));
}

// ----------------------------------------------------- per-element rules --

void TstOverpassParser::validNodeWayAndRelationAreParsed()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("valid_mixed.json")), 1700000000, berlinBox());
    QVERIFY(r.ok);
    QVERIFY(r.error.isEmpty());
    QCOMPARE(r.records.size(), 3);
    QCOMPARE(r.dropped, 0);

    const ToiletRecord *node = find(r, 1234567890);
    QVERIFY(node);
    QCOMPARE(node->osmType, QStringLiteral("node"));
    QCOMPARE(node->lat, 52.52010);
    QCOMPARE(node->lon, 13.40495);
    QCOMPARE(node->fetchedAtUtc, qint64(1700000000));
    QCOMPARE(node->openingHours, QStringLiteral("Mo-Fr 06:00-22:00"));
    QCOMPARE(node->operatorName, QStringLiteral("Deutsche Bahn"));
    QCOMPARE(node->disposal, QStringLiteral("flush"));
    QCOMPARE(node->checkDate, QStringLiteral("2026-01-15"));

    // `out center` points are what a way/relation contributes.
    const ToiletRecord *way = find(r, 42);
    QVERIFY(way);
    QCOMPARE(way->osmType, QStringLiteral("way"));
    QCOMPARE(way->lat, 52.52100);
    QCOMPARE(way->lon, 13.40600);

    const ToiletRecord *rel = find(r, 77);
    QVERIFY(rel);
    QCOMPARE(rel->osmType, QStringLiteral("relation"));
    QCOMPARE(rel->lat, 52.51900);
    QCOMPARE(rel->fee, QStringLiteral("yes"));
}

void TstOverpassParser::wayOrRelationWithoutUsableCentreIsDropped()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("missing_center.json")), 100, berlinBox());
    QVERIFY(r.ok);
    // Three unusable (no center, no center, center is an array — where
    // toObject() would silently give {} and then lat/lon 0,0), one good.
    QCOMPARE(r.dropped, 3);
    QCOMPARE(r.records.size(), 1);
    QCOMPARE(r.records.first().osmId, qint64(4));
    // Nothing landed at null island.
    for (int i = 0; i < r.records.size(); ++i) {
        QVERIFY(r.records.at(i).lat != 0.0);
        QVERIFY(r.records.at(i).lon != 0.0);
    }
}

void TstOverpassParser::typeConfusionElementsAreDropped()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("bad_types.json")), 100, berlinBox());
    QVERIFY(r.ok);
    // Exactly one element in that fixture is well-formed (id 21, whose tag
    // values are of assorted wrong types — those are ignored individually
    // rather than dropping the element).
    QCOMPARE(r.records.size(), 1);
    QCOMPARE(r.records.first().osmId, qint64(21));
    QCOMPARE(r.dropped, 16);

    // "id": 9007199254740993 parses to 9007199254740992 (2^53 collides).
    // Neither spelling may end up in the cache.
    QVERIFY(!find(r, 9007199254740993LL));
    QVERIFY(!find(r, 9007199254740992LL));
    // A string id must never become 0 via toDouble().
    QVERIFY(!find(r, 0));
    QVERIFY(!find(r, 5));
    // Out-of-range and non-numeric coordinates are gone.
    QVERIFY(!find(r, 11));
    QVERIFY(!find(r, 13));

    const ToiletRecord *rec = &r.records.first();
    // "name": 42 is not a string -> ignored, not coerced to "42".
    QVERIFY(rec->name.isEmpty());
    QVERIFY(rec->fee.isEmpty());            // ["yes"]
    QVERIFY(rec->description.isEmpty());    // {"x":1}
    QVERIFY(rec->level.isEmpty());          // null
    QVERIFY(rec->charge.isEmpty());         // true
    // ...while the one genuinely-string tag on that element is kept.
    QCOMPARE(rec->openingHours, QStringLiteral("Mo-Su 00:00-24:00"));
}

// --------------------------------------------------------------- tags ----

void TstOverpassParser::allowlistDiscardsEverythingElse()
{
    // The fixture's first element carries website, url, image, phone, email,
    // wikipedia, wikidata, contact:website, mapillary, source:date and note.
    // None may reach a record: a URL or phone number there is something the
    // UI or an external handler could be tricked into opening or dialling.
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("valid_mixed.json")), 100, berlinBox());
    QVERIFY(r.ok);
    const ToiletRecord *rec = find(r, 1234567890);
    QVERIFY(rec);

    QStringList all;
    all << rec->name << rec->fee << rec->charge << rec->openingHours << rec->access
        << rec->wheelchair << rec->changingTable << rec->unisex << rec->male
        << rec->female << rec->disposal << rec->operatorName << rec->description
        << rec->level << rec->checkDate << rec->osmType;
    const QString joined = all.join(QLatin1Char('\n'));

    QVERIFY(!joined.contains(QStringLiteral("evil.example")));
    QVERIFY(!joined.contains(QStringLiteral("http")));
    QVERIFY(!joined.contains(QStringLiteral("://")));
    QVERIFY(!joined.contains(QStringLiteral("+49")));
    QVERIFY(!joined.contains(QStringLiteral("a@b.c")));
    QVERIFY(!joined.contains(QStringLiteral("de:WC")));
    QVERIFY(!joined.contains(QStringLiteral("Q1")));
    QVERIFY(!joined.contains(QStringLiteral("mapillary")));
    QVERIFY(!joined.contains(QStringLiteral("abc")));
    QVERIFY(!joined.contains(QStringLiteral("internal")));

    // The allowlisted ones did come through.
    QCOMPARE(rec->access, QStringLiteral("yes"));
    QCOMPARE(rec->wheelchair, QStringLiteral("yes"));
    QCOMPARE(rec->charge, QStringLiteral("0.50 EUR"));
}

void TstOverpassParser::diaperIsReadOnlyWhenChangingTableIsAbsent()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("diaper.json")), 100, berlinBox());
    QVERIFY(r.ok);
    QCOMPARE(r.records.size(), 3);
    QCOMPARE(find(r, 1)->changingTable, QStringLiteral("yes"));   // alias used
    QCOMPARE(find(r, 2)->changingTable, QStringLiteral("no"));    // modern key wins
    QVERIFY(find(r, 3)->changingTable.isEmpty());                 // non-string alias ignored
}

void TstOverpassParser::tagValuesAreSanitisedAndTruncated()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("valid_mixed.json")), 100, berlinBox());
    QVERIFY(r.ok);
    const ToiletRecord *rec = find(r, 1234567890);
    QVERIFY(rec);

    // Tag values are sanitised: the ANSI ESC, zero-width padding, tab and the
    // RLO (which could make a paid toilet read as free) are gone.
    QVERIFY(!rec->name.contains(QChar(0x001B)));
    QVERIFY(!rec->name.contains(QChar(0x200B)));
    QVERIFY(!rec->name.contains(QChar(0x2060)));
    QVERIFY(!rec->name.contains(QChar(0x0009)));
    QCOMPARE(rec->name, QStringLiteral("Bahnhof WC[31m tail"));
    QVERIFY(!rec->fee.contains(QChar(0x202E)));
    QCOMPARE(rec->fee, QStringLiteral("no on :eef"));

    // Length caps: description 1000 (the fixture supplies 1500).
    QCOMPARE(rec->description.size(), 1000);
}

// ----------------------------------------------------- requested box ----

void TstOverpassParser::elementsOutsideTheRequestedBoxAreDropped()
{
    // Box (52.51, 13.39, 52.53, 13.41), slack 0.001 deg per axis.
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("out_of_box.json")), 100, berlinBox());
    QVERIFY(r.ok);

    QVERIFY(find(r, 1));                   // inside
    QVERIFY(find(r, 2));                   // 0.0005 deg outside -> inside the slack
    QVERIFY(!find(r, 3));                  // 1 deg north
    QVERIFY(!find(r, 4));                  // 1 deg east
    QVERIFY(!find(r, 5));                  // 0.0011 deg outside -> beyond the slack
    QCOMPARE(r.records.size(), 2);
    QCOMPARE(r.dropped, 3);
    QCOMPARE(OverpassParser::boxSlackDeg(), 0.001);
}

void TstOverpassParser::anInvalidBoxDisablesOnlyTheBoxCheck()
{
    const OverpassParser::ParseResult r =
        OverpassParser::parse(fixture(QStringLiteral("out_of_box.json")), 100, BBox());
    QVERIFY(r.ok);
    QCOMPARE(r.records.size(), 5);   // no containment filter...
    QCOMPARE(r.dropped, 0);
    // ...but every other rule still applied.
    const OverpassParser::ParseResult bad =
        OverpassParser::parse(fixture(QStringLiteral("bad_types.json")), 100, BBox());
    QCOMPARE(bad.records.size(), 1);
}

QTEST_APPLESS_MAIN(TstOverpassParser)
#include "tst_overpassparser.moc"
