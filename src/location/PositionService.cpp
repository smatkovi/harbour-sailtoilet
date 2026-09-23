#include "PositionService.h"

#include "../app/Logging.h"

#include <QDateTime>
#include <QGeoCoordinate>

#include <cmath>

const int PositionService::kUpdateIntervalMs;
const int PositionService::kWatchdogMs;
const int PositionService::kMaxSampleAgeSec;
const int PositionService::kCoarseAccuracyM;

PositionService::PositionService(QObject *parent)
    : QObject(parent)
    , m_source(nullptr)
    , m_demand(0)
    , m_appActive(false)
    , m_state(Idle)
    , m_hasFix(false)
    , m_courseDeg(qQNaN())
    , m_unbalancedReleases(0)
{
    m_sample.accuracyM = qQNaN();
    m_watchdog.setSingleShot(true);
    m_watchdog.setInterval(kWatchdogMs);
    connect(&m_watchdog, &QTimer::timeout, this, &PositionService::onWatchdog);
}

PositionService::~PositionService()
{
    teardownSource();
}

// ---- read-only surface -------------------------------------------------

int PositionService::state() const           { return int(m_state); }
bool PositionService::hasFix() const         { return m_hasFix; }
double PositionService::latitude() const     { return m_sample.valid ? m_sample.lat : qQNaN(); }
double PositionService::longitude() const    { return m_sample.valid ? m_sample.lon : qQNaN(); }
double PositionService::horizontalAccuracyM() const { return m_sample.accuracyM; }
double PositionService::courseDeg() const    { return m_courseDeg; }
qint64 PositionService::fixTimeUtc() const   { return m_sample.utc; }
int PositionService::demand() const          { return m_demand; }
bool PositionService::active() const         { return m_source != nullptr; }

bool PositionService::coarse() const
{
    // Unknown accuracy is not coarse: claiming "approximate" would be a guess.
    return std::isfinite(m_sample.accuracyM) && m_sample.accuracyM > double(kCoarseAccuracyM);
}

const PositionSample &PositionService::lastSample() const
{
    return m_sample;
}

void PositionService::setSourceFactory(const SourceFactory &factory)
{
    m_factory = factory;
}

void PositionService::setState(State s)
{
    if (m_state == s) {
        return;
    }
    m_state = s;
    // The state enum only. No coordinate, no accuracy, no who.
    qCDebug(lcLoc, "PositionService: state=%d", int(s));
    emitDiagStatus();
    emit stateChanged();
}

void PositionService::emitDiagStatus()
{
    // Two enums/counts. Never the who string, never a fix.
    qDiag("diag: position state=%d demand=%d", int(m_state), m_demand);
}

// ---- demand -------------------------------------------------------------

void PositionService::acquire(const QString &who)
{
    Q_UNUSED(who)                     // never stored, never logged
    ++m_demand;
    emitDiagStatus();
    emit demandChanged();
    reconcile();
}

void PositionService::release(const QString &who)
{
    Q_UNUSED(who)
    if (m_demand <= 0) {
        // Clamp, never go negative: a negative counter would make later
        // acquire/release pairs miscount.
        ++m_unbalancedReleases;
        qCWarning(lcLoc, "PositionService: unbalanced release ignored (total %d)",
                  m_unbalancedReleases);
        m_demand = 0;
        reconcile();
        return;
    }
    --m_demand;
    emitDiagStatus();
    emit demandChanged();
    reconcile();
}

void PositionService::setApplicationActive(bool activeNow)
{
    if (m_appActive == activeNow) {
        return;
    }
    m_appActive = activeNow;
    reconcile();
}

void PositionService::reconcile()
{
    const bool shouldRun = (m_demand > 0) && m_appActive;

    if (!shouldRun) {
        // Stop and delete regardless of demand; the source is not kept warm.
        const bool wasRunning = m_source != nullptr;
        teardownSource();
        if (wasRunning || m_state == Acquiring) {
            setState(Idle);
        }
        return;
    }

    if (m_source) {
        return;                        // already running; nothing to do
    }
    startSource();
}

QGeoPositionInfoSource *PositionService::createSource()
{
    if (m_factory) {
        return m_factory(this);
    }
    return QGeoPositionInfoSource::createDefaultSource(this);
}

void PositionService::startSource()
{
    m_source = createSource();
    if (!m_source) {
        qCWarning(lcLoc, "PositionService: no position source available");
        setState(Unavailable);
        emit activeChanged();
        return;
    }

    connect(m_source, &QGeoPositionInfoSource::positionUpdated,
            this, &PositionService::onPositionUpdated);
    connect(m_source, static_cast<void (QGeoPositionInfoSource::*)(QGeoPositionInfoSource::Error)>(
                &QGeoPositionInfoSource::error),
            this, &PositionService::onSourceError);
    connect(m_source, &QGeoPositionInfoSource::updateTimeout,
            this, &PositionService::onUpdateTimeout);

    // Satellite-only would never fix indoors, which is exactly where a
    // "nearest toilet" query gets asked; AllPositioningMethods also lets
    // geoclue serve cell/wifi positions.
    m_source->setPreferredPositioningMethods(QGeoPositionInfoSource::AllPositioningMethods);
    m_source->setUpdateInterval(kUpdateIntervalMs);
    m_source->startUpdates();

    setState(m_hasFix ? Fixed : Acquiring);
    if (!m_hasFix) {
        m_watchdog.start();
    }
    emit activeChanged();
}

void PositionService::teardownSource()
{
    m_watchdog.stop();
    if (!m_source) {
        return;
    }
    m_source->stopUpdates();
    m_source->disconnect(this);
    m_source->deleteLater();
    m_source = nullptr;
    emit activeChanged();
}

// ---- sample acceptance --------------------------------------------------

void PositionService::onPositionUpdated(const QGeoPositionInfo &info)
{
    if (!info.isValid()) {
        return;
    }
    const QGeoCoordinate c = info.coordinate();
    if (!c.isValid()) {
        return;
    }
    const double lat = c.latitude();
    const double lon = c.longitude();
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return;
    }

    const QDateTime ts = info.timestamp();
    if (!ts.isValid()) {
        return;
    }
    const qint64 nowUtc = QDateTime::currentMSecsSinceEpoch() / 1000;
    const qint64 sampleUtc = ts.toMSecsSinceEpoch() / 1000;
    // Within 60 s of now, in either direction: a stale cached fix from a
    // previous session is not "where you are", and a far-future timestamp
    // is a broken provider.
    if (qAbs(nowUtc - sampleUtc) > qint64(kMaxSampleAgeSec)) {
        qCDebug(lcLoc, "PositionService: sample rejected (timestamp out of window)");
        return;
    }

    double accuracy = qQNaN();
    if (info.hasAttribute(QGeoPositionInfo::HorizontalAccuracy)) {
        const double a = info.attribute(QGeoPositionInfo::HorizontalAccuracy);
        // Non-finite or non-positive accuracy is "unknown", not "perfect".
        if (std::isfinite(a) && a > 0.0) {
            accuracy = a;
        }
    }

    double course = qQNaN();
    if (info.hasAttribute(QGeoPositionInfo::Direction)) {
        const double d = info.attribute(QGeoPositionInfo::Direction);
        if (std::isfinite(d) && d >= 0.0 && d <= 360.0) {
            course = d;
        }
    }

    m_watchdog.stop();
    m_sample.lat = lat;
    m_sample.lon = lon;
    m_sample.accuracyM = accuracy;
    m_sample.utc = sampleUtc;
    m_sample.valid = true;
    m_courseDeg = course;

    if (!m_hasFix) {
        m_hasFix = true;
        emit hasFixChanged();
    }
    setState(Fixed);
    emit positionChanged();
    // No coordinate is logged here, deliberately.
    emit fixAccepted(lat, lon, accuracy, sampleUtc);
}

void PositionService::onUpdateTimeout()
{
    // geoclue emits updateTimeout every update interval while its providers
    // warm up. That means "no sample this interval", not "unavailable", so no
    // state is written here; onWatchdog() alone decides Unavailable.
    // The source keeps trying, so it is not torn down either.
}

void PositionService::onSourceError(QGeoPositionInfoSource::Error error)
{
    if (error == QGeoPositionInfoSource::NoError) {
        return;
    }
    qCDebug(lcLoc, "PositionService: source error %d", int(error));
    // The QGeoPositionInfoSource::Error enum only.
    qDiag("diag: position source error %d", int(error));

    const bool terminal = (error == QGeoPositionInfoSource::AccessError
                           || error == QGeoPositionInfoSource::ClosedError);
    if (!terminal) {
        // geoclue reports a transient error while its providers warm up.
        // Aborting here destroys a session that was still going to deliver.
        return;
    }
    teardownSource();
    setState(Disabled);
}

void PositionService::onWatchdog()
{
    if (m_hasFix || !m_source) {
        return;
    }
    qDiag("diag: no fix within watchdog");
    // No fix in 20 s. Keep the source running (it may still succeed) but
    // tell the UI, so it can offer searching where the map is instead.
    setState(Unavailable);
}
