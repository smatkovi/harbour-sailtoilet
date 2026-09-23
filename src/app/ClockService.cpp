// ClockService.cpp — see ClockService.h. Portions adapted from
// harbour-sailtide (MIT licence, same author).

#include "ClockService.h"

#include <QDateTime>

ClockService::ClockService(QObject *parent)
    : QObject(parent)
    , m_active(true)
{
    // Single-shot and re-armed on every tick: a repeating timer would drift
    // off the minute boundary, so cache-age labels would flip at arbitrary
    // moments instead of on the minute.
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &ClockService::onTick);
    scheduleNextTick();
}

qint64 ClockService::nowUtc() const
{
    // Always fresh, never a cached member: a resumed binding must not be
    // able to observe a stale value from before the pause.
    return QDateTime::currentMSecsSinceEpoch() / 1000;
}

bool ClockService::active() const
{
    return m_active;
}

void ClockService::setActive(bool on)
{
    if (m_active == on) {
        return;
    }
    m_active = on;
    emit activeChanged();

    if (!m_active) {
        m_timer.stop();     // no wakeups while not active
    } else {
        onTick();           // immediate tick, then the minute cadence
    }
}

void ClockService::setApplicationActive(bool applicationActive)
{
    setActive(applicationActive);
}

void ClockService::onTick()
{
    emit nowUtcChanged();
    if (m_active) {
        scheduleNextTick();
    }
}

void ClockService::scheduleNextTick()
{
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 msIntoMinute = nowMs % 60000;
    const qint64 msUntilNextMinute = 60000 - msIntoMinute;
    m_timer.start(static_cast<int>(msUntilNextMinute > 0 ? msUntilNextMinute : 60000));
}
