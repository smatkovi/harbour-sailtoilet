// AppPaths.cpp — see AppPaths.h. Portions adapted from harbour-sailtide
// (MIT licence, same author).

#include "AppPaths.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace {

// Create recursively, then force the permission bits to exactly 0700.
// Idempotent, so an existing directory with looser bits is tightened.
QString ensureDir0700(const QString &path)
{
    if (path.isEmpty()) {
        return path;
    }
    QDir().mkpath(path);
    QFile::setPermissions(path,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return path;
}

} // namespace

namespace AppPaths {

QString dataDir()
{
    return ensureDir0700(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
}

QString cacheDir()
{
    return ensureDir0700(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
}

QString dbPath()
{
    return dataDir() + QLatin1String("/sailtoilet.db");
}

QString settingsPath()
{
    return dataDir() + QLatin1String("/settings.conf");
}

QString tileCacheDir()
{
    return ensureDir0700(cacheDir() + QLatin1String("/tiles"));
}

} // namespace AppPaths
