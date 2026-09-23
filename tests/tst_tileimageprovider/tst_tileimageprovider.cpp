// The tile decode path:
//   - the image:// id is parsed with an anchored digits-only pattern and
//     range-checked before any tile math;
//   - tile bytes are decoded with format autodetection off, format forced to
//     "png", and the header size checked before read(), so a dimension bomb
//     is rejected without an allocation (Qt 5.6 has no
//     QImageReader::setAllocationLimit). Network and disk-cache bytes share
//     this one path.
//
// The 30000x30000 IHDR fixture is hand-crafted with a correct CRC, so it is
// rejected by the size check and not by libpng's chunk validation.

#include <QtTest>
#include <QBuffer>
#include <QImage>
#include <QImageWriter>
#include <QPainter>

#include "map/TileImageProvider.h"
#include "support/TestWiring.h"

using namespace TileImageValidation;

namespace {

QByteArray pngOfSize(int w, int h)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(QColor(20, 120, 200));
    QPainter p(&img);
    p.fillRect(0, 0, w / 2, h / 2, QColor(240, 240, 240));
    p.end();

    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    QImageWriter w2(&buf, "png");
    if (!w2.write(img)) return QByteArray();
    return out;
}

QByteArray jpegOfSize(int w, int h)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(QColor(10, 200, 10));
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    QImageWriter writer(&buf, "jpeg");
    if (!writer.write(img)) return QByteArray();
    return out;
}

quint32 crc32Of(const QByteArray &data)
{
    static quint32 table[256];
    static bool built = false;
    if (!built) {
        for (quint32 n = 0; n < 256; ++n) {
            quint32 c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            }
            table[n] = c;
        }
        built = true;
    }
    quint32 c = 0xffffffffu;
    for (int i = 0; i < data.size(); ++i) {
        c = table[(c ^ quint8(data.at(i))) & 0xff] ^ (c >> 8);
    }
    return c ^ 0xffffffffu;
}

void appendBE32(QByteArray &out, quint32 v)
{
    out.append(char((v >> 24) & 0xff));
    out.append(char((v >> 16) & 0xff));
    out.append(char((v >> 8) & 0xff));
    out.append(char(v & 0xff));
}

// A structurally valid PNG header declaring a huge image (30000x30000 is
// ~3.6 GB decoded).
QByteArray dimensionBombPng(quint32 w, quint32 h)
{
    QByteArray out;
    const char sig[8] = { char(0x89), 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    out.append(sig, 8);

    QByteArray ihdr;
    ihdr.append("IHDR", 4);
    appendBE32(ihdr, w);
    appendBE32(ihdr, h);
    ihdr.append(char(8));   // bit depth
    ihdr.append(char(2));   // colour type: truecolour
    ihdr.append(char(0));   // compression
    ihdr.append(char(0));   // filter
    ihdr.append(char(0));   // interlace

    appendBE32(out, 13);
    out.append(ihdr);
    appendBE32(out, crc32Of(ihdr));

    // libpng reads ahead of IHDR, so a signature+IHDR-only file fails as a
    // read error rather than reporting its declared size. A (garbage) IDAT
    // and an IEND make it a structurally complete PNG whose header parses —
    // which is exactly the shape of a real dimension bomb: a small file
    // declaring an enormous canvas.
    QByteArray idat;
    idat.append("IDAT", 4);
    const char z[] = { 0x78, char(0x9c), 0x63, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01 };
    idat.append(z, int(sizeof(z)));
    appendBE32(out, quint32(idat.size() - 4));
    out.append(idat);
    appendBE32(out, crc32Of(idat));

    QByteArray iend;
    iend.append("IEND", 4);
    appendBE32(out, 0);
    out.append(iend);
    appendBE32(out, crc32Of(iend));
    return out;
}

QByteArray minimalGif()
{
    QByteArray out("GIF89a");
    const char rest[] = { 1, 0, 1, 0, char(0x80), 0, 0,
                          char(0xff), char(0xff), char(0xff), 0, 0, 0,
                          ',', 0, 0, 0, 0, 1, 0, 1, 0, 0,
                          2, 2, 68, 1, 0, ';' };
    out.append(rest, int(sizeof(rest)));
    return out;
}

} // namespace

class tst_TileImageProvider : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();

    // image:// id parsing
    void idParsing_data();
    void idParsing();
    void idRangeIsExhaustiveAtEveryZoom();

    // decoding
    void acceptsRealTile();
    void rejectsWrongSize();
    void rejectsDimensionBombBeforeRead();
    void rejectsJpegRenamedPng();
    void rejectsGif();
    void rejectsEmptyBody();
    void rejectsTruncatedPng();
    void rejectsGarbage();
    void neverScalesOrLeavesPartialOutput();

private:
    QByteArray m_goodTile;
};

void tst_TileImageProvider::initTestCase()
{
    TST_INSTALL_WIRING_MESSAGE_HANDLER();
    m_goodTile = pngOfSize(256, 256);
    QVERIFY2(!m_goodTile.isEmpty(), "host Qt cannot write PNG; fixture unavailable");
}

void tst_TileImageProvider::idParsing_data()
{
    QTest::addColumn<QString>("id");
    QTest::addColumn<bool>("valid");

    // Accepted
    QTest::newRow("min-zoom") << "2/0/0" << true;
    QTest::newRow("berlin-z14") << "14/8802/5373" << true;
    QTest::newRow("max-zoom-max-index") << "19/524287/524287" << true;
    QTest::newRow("z19-zero") << "19/0/0" << true;

    // Rejects
    QTest::newRow("path-traversal") << "../../etc/passwd" << false;
    QTest::newRow("traversal-in-index") << "14/../5373" << false;
    QTest::newRow("negative-x") << "14/-1/5373" << false;
    QTest::newRow("negative-z") << "-1/0/0" << false;
    QTest::newRow("exponent") << "1e3/0/0" << false;
    QTest::newRow("float") << "14.0/1/1" << false;
    QTest::newRow("zoom-too-high") << "20/0/0" << false;
    QTest::newRow("zoom-too-low") << "1/0/0" << false;
    QTest::newRow("zoom-zero") << "0/0/0" << false;
    QTest::newRow("index-out-of-range") << "19/524288/0" << false;
    QTest::newRow("index-out-of-range-y") << "14/0/16384" << false;
    QTest::newRow("empty") << "" << false;
    QTest::newRow("only-slashes") << "//" << false;
    QTest::newRow("two-parts") << "14/8802" << false;
    QTest::newRow("four-parts") << "14/8802/5373/1" << false;
    QTest::newRow("trailing-slash") << "14/8802/5373/" << false;
    QTest::newRow("leading-slash") << "/14/8802/5373" << false;
    QTest::newRow("leading-zeros-zoom") << "014/8802/5373" << false;
    QTest::newRow("overlong-index") << "14/00000008802/5373" << false;
    QTest::newRow("overlong-zoom") << "119/0/0" << false;
    QTest::newRow("whitespace") << " 14/8802/5373" << false;
    QTest::newRow("trailing-whitespace") << "14/8802/5373 " << false;
    QTest::newRow("newline-injection") << "14/8802/5373\n../x" << false;
    QTest::newRow("plus-sign") << "+14/1/1" << false;
    QTest::newRow("hex") << "0x0e/1/1" << false;
    QTest::newRow("query") << "14/8802/5373?x=1" << false;
    QTest::newRow("extension") << "14/8802/5373.png" << false;
    QTest::newRow("unicode-digits") << QString::fromUtf8("\xd9\xa1\xd9\xa4/1/1") << false;
    QTest::newRow("huge") << "99/99999999/99999999" << false;
}

void tst_TileImageProvider::idParsing()
{
    QFETCH(QString, id);
    QFETCH(bool, valid);

    int z = -99, x = -99, y = -99;
    const bool ok = parseTileId(id, z, x, y);
    QCOMPARE(ok, valid);
    if (!ok) {
        // A rejected id must leave the outputs untouched — nothing derived.
        QCOMPARE(z, -99);
        QCOMPARE(x, -99);
        QCOMPARE(y, -99);
    } else {
        QVERIFY(z >= TileProvider::kZoomMin && z <= TileProvider::kZoomMax);
        QVERIFY(x >= 0 && x < (1 << z));
        QVERIFY(y >= 0 && y < (1 << z));
    }
}

void tst_TileImageProvider::idRangeIsExhaustiveAtEveryZoom()
{
    for (int z = TileProvider::kZoomMin; z <= TileProvider::kZoomMax; ++z) {
        const int span = 1 << z;
        int pz = 0, px = 0, py = 0;
        QVERIFY(parseTileId(QString("%1/%2/%3").arg(z).arg(span - 1).arg(span - 1), pz, px, py));
        QCOMPARE(pz, z);
        QCOMPARE(px, span - 1);
        int dz = -1, dx = -1, dy = -1;
        QVERIFY(!parseTileId(QString("%1/%2/0").arg(z).arg(span), dz, dx, dy));
        QVERIFY(!parseTileId(QString("%1/0/%2").arg(z).arg(span), dz, dx, dy));
    }
}

void tst_TileImageProvider::acceptsRealTile()
{
    QImage img;
    RejectReason why = BadId;
    QVERIFY(validateAndDecodePng(m_goodTile, img, &why));
    QCOMPARE(int(why), int(NotRejected));
    QVERIFY(!img.isNull());
    QCOMPARE(img.size(), QSize(256, 256));
}

void tst_TileImageProvider::rejectsWrongSize()
{
    const QByteArray odd = pngOfSize(257, 256);
    QVERIFY(!odd.isEmpty());
    QImage img;
    RejectReason why = NotRejected;
    QVERIFY(!validateAndDecodePng(odd, img, &why));
    QCOMPARE(int(why), int(BadHeaderSize));
    QVERIFY(img.isNull());

    const QByteArray tiny = pngOfSize(1, 1);
    QImage img2;
    QVERIFY(!validateAndDecodePng(tiny, img2, &why));
    QCOMPARE(int(why), int(BadHeaderSize));

    const QByteArray big = pngOfSize(512, 512);
    QImage img3;
    QVERIFY(!validateAndDecodePng(big, img3, &why));
    QCOMPARE(int(why), int(BadHeaderSize));
}

void tst_TileImageProvider::rejectsDimensionBombBeforeRead()
{
    // 30000x30000 would be ~3.6 GB decoded. The reason must be BadHeaderSize,
    // which shows read() was never reached.
    const QByteArray bomb = dimensionBombPng(30000, 30000);
    QImage img;
    RejectReason why = NotRejected;

    QElapsedTimer t;
    t.start();
    QVERIFY(!validateAndDecodePng(bomb, img, &why));
    QCOMPARE(int(why), int(BadHeaderSize));
    QVERIFY(img.isNull());
    QVERIFY2(t.elapsed() < 2000, "header rejection must be immediate");

    // Sanity check on the fixture itself: the reader really does see the
    // declared 30000x30000, so the size check is what rejected it.
    QBuffer buf;
    buf.setData(bomb);
    buf.open(QIODevice::ReadOnly);
    QImageReader r(&buf);
    r.setAutoDetectImageFormat(false);
    r.setFormat("png");
    QVERIFY(r.canRead());
    QCOMPARE(r.size(), QSize(30000, 30000));

    // A bomb that also lies about being small is still caught after decode.
    const QByteArray bomb2 = dimensionBombPng(65535, 65535);
    QImage img2;
    QVERIFY(!validateAndDecodePng(bomb2, img2, &why));
    QCOMPARE(int(why), int(BadHeaderSize));
}

void tst_TileImageProvider::rejectsJpegRenamedPng()
{
    const QByteArray jpeg = jpegOfSize(256, 256);
    if (jpeg.isEmpty()) {
        QSKIP("host Qt has no JPEG writer; fixture unavailable");
    }
    QImage img;
    RejectReason why = NotRejected;
    QVERIFY(!validateAndDecodePng(jpeg, img, &why));
    QCOMPARE(int(why), int(CannotRead)); // autodetect off: never routed to the JPEG plugin
    QVERIFY(img.isNull());
}

void tst_TileImageProvider::rejectsGif()
{
    QImage img;
    RejectReason why = NotRejected;
    QVERIFY(!validateAndDecodePng(minimalGif(), img, &why));
    QCOMPARE(int(why), int(CannotRead));
    QVERIFY(img.isNull());
}

void tst_TileImageProvider::rejectsEmptyBody()
{
    QImage img;
    RejectReason why = NotRejected;
    QVERIFY(!validateAndDecodePng(QByteArray(), img, &why));
    QCOMPARE(int(why), int(EmptyBody));
    QVERIFY(img.isNull());
}

void tst_TileImageProvider::rejectsTruncatedPng()
{
    QImage img;
    RejectReason why = NotRejected;

    // Truncated mid-IDAT: the header is fine, the decode fails.
    const QByteArray half = m_goodTile.left(m_goodTile.size() / 2);
    QVERIFY(!validateAndDecodePng(half, img, &why));
    QVERIFY2(why == DecodeFailed || why == CannotRead || why == BadHeaderSize,
             qPrintable(QString("reason=%1").arg(int(why))));
    QVERIFY(img.isNull());

    // Truncated inside the signature.
    QImage img2;
    QVERIFY(!validateAndDecodePng(m_goodTile.left(4), img2, &why));
    QVERIFY(img2.isNull());

    // Signature only.
    QImage img3;
    QVERIFY(!validateAndDecodePng(m_goodTile.left(8), img3, &why));
    QVERIFY(img3.isNull());

    // Header intact, everything after IHDR gone.
    QImage img4;
    QVERIFY(!validateAndDecodePng(m_goodTile.left(33), img4, &why));
    QVERIFY(img4.isNull());
}

void tst_TileImageProvider::rejectsGarbage()
{
    QImage img;
    RejectReason why = NotRejected;
    QVERIFY(!validateAndDecodePng(QByteArray("not an image at all"), img, &why));
    QVERIFY(img.isNull());

    QVERIFY(!validateAndDecodePng(QByteArray("<svg xmlns='http://www.w3.org/2000/svg'/>"), img, &why));
    QVERIFY(img.isNull());

    QVERIFY(!validateAndDecodePng(QByteArray(4096, '\0'), img, &why));
    QVERIFY(img.isNull());

    // A PNG signature followed by rubbish.
    QByteArray fake;
    const char sig[8] = { char(0x89), 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    fake.append(sig, 8);
    fake.append(QByteArray(512, 'A'));
    QVERIFY(!validateAndDecodePng(fake, img, &why));
    QVERIFY(img.isNull());
}

void tst_TileImageProvider::neverScalesOrLeavesPartialOutput()
{
    // The output image is only ever assigned on full success, so a caller
    // that ignores the return value still gets a null image (which makes the
    // QML Image fall back to the z-1 ancestor tile).
    QImage img = QImage(); // caller's null
    QVERIFY(!validateAndDecodePng(pngOfSize(128, 128), img));
    QVERIFY(img.isNull());

    QVERIFY(validateAndDecodePng(m_goodTile, img));
    QCOMPARE(img.size(), QSize(TileProvider::kTileSize, TileProvider::kTileSize));
}

QTEST_MAIN(tst_TileImageProvider)
#include "tst_tileimageprovider.moc"
