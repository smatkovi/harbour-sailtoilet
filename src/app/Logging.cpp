#include "Logging.h"

#include <QByteArray>

Q_LOGGING_CATEGORY(lcApp,    "sailtoilet.app",      QtWarningMsg)
Q_LOGGING_CATEGORY(lcNet,    "sailtoilet.net",      QtWarningMsg)
Q_LOGGING_CATEGORY(lcData,   "sailtoilet.data",     QtWarningMsg)
Q_LOGGING_CATEGORY(lcMap,    "sailtoilet.map",      QtWarningMsg)
Q_LOGGING_CATEGORY(lcLoc,    "sailtoilet.location", QtWarningMsg)
Q_LOGGING_CATEGORY(lcSearch, "sailtoilet.search",   QtWarningMsg)
// Warning level so its qCWarning()s pass Qt's filter; the only gate is the
// Diag::enabled() boolean below (see the header).
Q_LOGGING_CATEGORY(lcDiag,   "sailtoilet.diag",     QtWarningMsg)

namespace Diag {

bool enabled()
{
    // Read once per process (thread-safe function-local static). Only the
    // exact value "1" enables it.
    static const bool s_enabled = (qgetenv("SAILTOILET_DIAG") == QByteArray("1"));
    return s_enabled;
}

} // namespace Diag
