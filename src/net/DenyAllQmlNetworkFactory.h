#ifndef SAILTOILET_DENYALLQMLNETWORKFACTORY_H
#define SAILTOILET_DENYALLQMLNETWORKFACTORY_H

// The QML engine has its own QNetworkAccessManager, separate from
// NetworkAccess, used implicitly by things that do not look like network
// code: <img> in RichText/StyledText, Image/BorderImage/AnimatedImage with a
// remote source, XMLHttpRequest, remote Loader sources and imports. Each
// would be a request to a host outside NetworkPolicy's allowlist.
//
// AppGraph installs this factory on the QQmlEngine before any QML is loaded;
// from then on every QML-originated request fails immediately with
// ContentAccessDenied and bumps deniedCount(). Image providers
// (image://theme, image://sailtoilet-tiles) do not use a QNAM and keep
// working; tiles reach the network only through TileLoader -> NetworkAccess.
//
// Qt 5.6 has no ready-made "already failed" reply, so DenyAllNetworkReply
// sets its error in the constructor and emits error()/finished() queued,
// because callers connect only after createRequest() returns.

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QQmlNetworkAccessManagerFactory>

class DenyAllNetworkReply : public QNetworkReply
{
    Q_OBJECT
public:
    DenyAllNetworkReply(QObject *parent, const QNetworkRequest &request,
                        QNetworkAccessManager::Operation op);

    void abort() override;
    qint64 bytesAvailable() const override;
    bool isSequential() const override;

protected:
    qint64 readData(char *data, qint64 maxlen) override;

private slots:
    void emitFailure();
};

class DenyAllNetworkAccessManager : public QNetworkAccessManager
{
    Q_OBJECT
public:
    explicit DenyAllNetworkAccessManager(QObject *parent = nullptr);

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request,
                                 QIODevice *outgoingData = nullptr) override;
};

class DenyAllQmlNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    DenyAllQmlNetworkFactory();
    ~DenyAllQmlNetworkFactory() override;

    QNetworkAccessManager *create(QObject *parent) override;

    // Process-wide count of QML-originated requests that were denied.
    // Non-zero means some QML element tried to fetch something.
    static int deniedCount();
    static void resetDeniedCount();
    static void noteDenied();
};

#endif // SAILTOILET_DENYALLQMLNETWORKFACTORY_H
