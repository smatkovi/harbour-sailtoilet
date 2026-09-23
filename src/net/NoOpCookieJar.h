#ifndef SAILTOILET_NOOPCOOKIEJAR_H
#define SAILTOILET_NOOPCOOKIEJAR_H

// Portions of this file are derived from harbour-sailtide
// (src/net/NoOpCookieJar.{h,cpp}), MIT licensed. Retained per CON-05.
//
// NoOpCookieJar: accepts nothing, returns nothing. Installed on the app's
// single QNetworkAccessManager so no endpoint or proxy can set a tracking
// cookie, and nothing that ever arrived can be sent back out.

#include <QNetworkCookieJar>
#include <QNetworkCookie>

class NoOpCookieJar : public QNetworkCookieJar
{
    Q_OBJECT
public:
    explicit NoOpCookieJar(QObject *parent = nullptr);

    bool setCookiesFromUrl(const QList<QNetworkCookie> &cookieList, const QUrl &url) override;
    QList<QNetworkCookie> cookiesForUrl(const QUrl &url) const override;
};

#endif // SAILTOILET_NOOPCOOKIEJAR_H
