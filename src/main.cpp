// main.cpp — SailToilet entry point.
//
// A shell: everything is built and wired in AppGraph, which has no
// Silica/sailfishapp dependency. <sailfishapp.h> comes with the Sailfish
// SDK, so this is the one file in src/ that the host test suites do not
// build.

#include <sailfishapp.h>

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQmlEngine>
#include <QQuickView>
#include <QScopedPointer>

#include <sys/stat.h>
#include <sys/types.h>

#include "app/AppGraph.h"
#include "app/AppLanguage.h"
#include "app/AppSettings.h"

int main(int argc, char *argv[])
{
    // Everything this process creates (database and WAL/SHM sidecars,
    // settings.conf, tile cache) is private to the user. The explicit
    // 0700/0600 modes set elsewhere back this up. Must run before any file
    // is opened.
    ::umask(077);

    // Debug output in this app's categories is off unless SAILTOILET_DEBUG=1.
    // Not a security control: QT_LOGGING_RULES overrides it, and release
    // builds compile qCDebug/qCInfo out anyway. The shipped diagnostic
    // lines are gated by Diag::enabled() (see app/Logging.h), not by this.
    if (qgetenv("SAILTOILET_DEBUG") != QByteArray("1")) {
        QLoggingCategory::setFilterRules(QStringLiteral("sailtoilet.*.debug=false"));
    }

    // Must precede the QGuiApplication so QStandardPaths resolves the
    // app-private directories AppPaths depends on.
    QGuiApplication::setOrganizationName(QStringLiteral("harbour-sailtoilet"));
    QGuiApplication::setApplicationName(QStringLiteral("harbour-sailtoilet"));

    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));

    // FR-54 / ADR-066: the stored language choice puts its translators above
    // the system-language one libsailfishapp just installed. Must run before
    // any tr()/qsTr() and before AppGraph::build() constructs AppSettings.
    // The result is deliberately ignored: false means "system" (nothing to
    // install) or a fault install() has already logged and rolled back, and
    // both leave the system language in place.
    (void)AppLanguage::install(app.data(), AppSettings::readStartupLanguage(),
                               SailfishApp::pathTo(QStringLiteral("translations")).toLocalFile());

    AppGraph::build();

    QScopedPointer<QQuickView> view(SailfishApp::createView());

    // The QML engine gets its deny-everything network factory and the tile
    // image provider before any QML is loaded.
    AppGraph::installOn(view->engine());

    // Positioning, network and the minute tick all follow
    // the application state from this one connection.
    QObject::connect(app.data(), &QGuiApplication::applicationStateChanged,
                     [](Qt::ApplicationState state) {
        AppGraph::setApplicationActive(state == Qt::ApplicationActive);
    });
    AppGraph::setApplicationActive(app->applicationState() == Qt::ApplicationActive);

    view->setSource(SailfishApp::pathTo(QStringLiteral("qml/harbour-sailtoilet.qml")));
    view->show();

    const int rc = app->exec();

    // Abort replies, cancel tiles, checkpoint the WAL, quit + wait the
    // worker (<= 2 s), sync settings.
    AppGraph::shutdown();

    return rc;
}
