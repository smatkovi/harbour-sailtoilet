#include "BuildInfo.h"

#include <QCoreApplication>
#include <QLatin1String>

#include "../net/Endpoints.h"

namespace BuildInfo {

QString appVersion()
{
    return QString(QLatin1String(APP_VERSION));
}

QString userAgent()
{
    // Compile-time constants only, no runtime input. tst_buildinfo pins the
    // exact bytes and that the version part is a non-empty x.y.z.
    return QStringLiteral("harbour-sailtoilet/%1 (SailfishOS; +%2)")
            .arg(appVersion(), QLatin1String(Endpoints::kProjectUrlName));
}

void publishToApplication()
{
    QCoreApplication::setApplicationVersion(appVersion());
}

} // namespace BuildInfo
