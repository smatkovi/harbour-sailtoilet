#ifndef SAILTOILET_CLOCKSERVICE_H
#define SAILTOILET_CLOCKSERVICE_H

// ClockService: QML singleton "ClockService" in harbour.sailtoilet 1.0.
// One app-wide, minute-aligned timer exposing nowUtc. Open-now evaluation,
// cache-age labels and opening-hours status bind to it instead of running
// their own timers.
//
// The timer is stopped while the application is not Qt::ApplicationActive
// and restarts with an immediate tick on resume, so a resumed page shows a
// correct value straight away.
//
// The class does not connect to QGuiApplication itself so it stays testable
// without a GUI; AppGraph wires applicationStateChanged to
// setApplicationActive().
//
// nowUtc() is always computed fresh from the system clock.
//
// Portions adapted from harbour-sailtide (MIT licence, same author):
//   Copyright (c) 2026 Linuxman. THE SOFTWARE IS PROVIDED "AS IS",
//   WITHOUT WARRANTY OF ANY KIND.

#include <QObject>
#include <QTimer>

class ClockService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qint64 nowUtc READ nowUtc NOTIFY nowUtcChanged)
    // true while the minute tick is running; mirrors application activity.
    // Read-only so that QML cannot become a second decider for the timer.
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit ClockService(QObject *parent = nullptr);

    qint64 nowUtc() const;

    bool active() const;

signals:
    void nowUtcChanged();
    void activeChanged();

private slots:
    // Private slot: AppGraph dispatches it by name, QML cannot reach it.
    // Wired to QGuiApplication::applicationStateChanged:
    //     setApplicationActive(state == Qt::ApplicationActive)
    void setApplicationActive(bool applicationActive);

    void onTick();

private:
    // Starting emits nowUtcChanged() immediately, then resumes the
    // minute-aligned cadence. Stopping emits nothing: bindings freeze at
    // their last value, which is fine because nothing is visible then.
    void setActive(bool on);

    void scheduleNextTick();

    QTimer m_timer;
    bool m_active;
};

#endif // SAILTOILET_CLOCKSERVICE_H
