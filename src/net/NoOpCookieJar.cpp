#include "NoOpCookieJar.h"

NoOpCookieJar::NoOpCookieJar(QObject *parent)
    : QNetworkCookieJar(parent)
{
}

bool NoOpCookieJar::setCookiesFromUrl(const QList<QNetworkCookie> &cookieList, const QUrl &url)
{
    Q_UNUSED(cookieList)
    Q_UNUSED(url)
    return false;   // accepts nothing, stores nothing
}

QList<QNetworkCookie> NoOpCookieJar::cookiesForUrl(const QUrl &url) const
{
    Q_UNUSED(url)
    return QList<QNetworkCookie>();   // sends nothing
}
