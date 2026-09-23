#ifndef SAILTOILET_POSITIONSERVICE_H
#define SAILTOILET_POSITIONSERVICE_H

// PositionService: QML singleton "PositionService" in harbour.sailtoilet 1.0.
//
// Wraps one lazily created QGeoPositionInfoSource (createDefaultSource,
// AllPositioningMethods, updateInterval = 2000 ms). The source runs
//
//        iff  demand > 0  &&  applicationState == Qt::ApplicationActive
//
// and that condition is evaluated only in reconcile(). When the app is not
// active the source is stopped and deleted regardless of demand, so a
// covered, blanked or backgrounded app holds no positioning session.
// `demand` is clamped at zero so an unbalanced release() can never keep the
// GPS alive.
//
// `who` is for debugging only: never logged, never stored.
//
// A sample is accepted only if isValid(), both coordinates are finite and in
// range, and the timestamp is within 60 s of now. A non-finite accuracy
// becomes NaN ("unknown"). `course` is read only when the Direction
// attribute is present.
//
// Nothing in this class logs a coordinate.
//
// setSourceFactory() is a test seam replacing createDefaultSource.
//
// setApplicationActive() is a private slot: every public slot of a
// QML-registered object is callable from QML, and no page may decide
// whether positioning runs. AppGraph invokes it by name. The QML-callable
// surface is exactly acquire(who) and release(who); a test pins this.
//
// Hardening carried over from harbour-sailtide (MIT licence, same author):
// a NON-TERMINAL source error while the geoclue providers warm up must not
// abort the session — the sibling project observed the client being
// replaced ~5 s after start, long before any real timeout.

#include "../geo/GeoTypes.h"

#include <QGeoPositionInfo>
#include <QGeoPositionInfoSource>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

class PositionService : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool hasFix READ hasFix NOTIFY hasFixChanged)
    Q_PROPERTY(double latitude READ latitude NOTIFY positionChanged)
    Q_PROPERTY(double longitude READ longitude NOTIFY positionChanged)
    Q_PROPERTY(double horizontalAccuracyM READ horizontalAccuracyM NOTIFY positionChanged)
    Q_PROPERTY(double courseDeg READ courseDeg NOTIFY positionChanged)
    Q_PROPERTY(qint64 fixTimeUtc READ fixTimeUtc NOTIFY positionChanged)
    Q_PROPERTY(bool coarse READ coarse NOTIFY positionChanged)
    // Anything the cover can reach must leave this at 0.
    Q_PROPERTY(int demand READ demand NOTIFY demandChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    enum State { Idle = 0, Acquiring = 1, Fixed = 2, Unavailable = 3, Disabled = 4 };
    Q_ENUM(State)

    typedef std::function<QGeoPositionInfoSource *(QObject *)> SourceFactory;

    explicit PositionService(QObject *parent = nullptr);
    ~PositionService() override;

    int state() const;
    bool hasFix() const;
    double latitude() const;
    double longitude() const;
    double horizontalAccuracyM() const;
    double courseDeg() const;
    qint64 fixTimeUtc() const;
    bool coarse() const;
    int demand() const;
    bool active() const;

    // The last accepted sample, for QueryPolicy. `valid` is false until one
    // has been accepted this session.
    const PositionSample &lastSample() const;

    // Test seam. Must be set before the first acquire().
    void setSourceFactory(const SourceFactory &factory);

    static const int kUpdateIntervalMs = 2000;
    static const int kWatchdogMs = 20000;
    static const int kMaxSampleAgeSec = 60;
    static const int kCoarseAccuracyM = 100;

signals:
    void stateChanged();
    void hasFixChanged();
    void positionChanged();
    void demandChanged();
    void activeChanged();
    void fixAccepted(double lat, double lon, double accM, qint64 utc);

public slots:
    // The entire QML-callable method surface. `who` is a page identifier
    // for debugging and is otherwise ignored.
    void acquire(const QString &who);
    void release(const QString &who);

protected:
    // Overridable for tests that prefer subclassing to a factory.
    virtual QGeoPositionInfoSource *createSource();

private slots:
    // Mirrors QGuiApplication::applicationStateChanged; invoked by name from
    // AppGraph. Private on purpose, see the class comment.
    void setApplicationActive(bool activeNow);
    void onPositionUpdated(const QGeoPositionInfo &info);
    void onUpdateTimeout();
    void onSourceError(QGeoPositionInfoSource::Error error);
    void onWatchdog();

private:
    // The only place positioning is started or stopped.
    void reconcile();
    void startSource();
    void teardownSource();
    void setState(State s);
    // The only call site of the position diag line; called from setState()
    // and wherever demandChanged() is emitted.
    void emitDiagStatus();

    QGeoPositionInfoSource *m_source;   // owned; deleted whenever not running
    SourceFactory m_factory;
    QTimer m_watchdog;

    int m_demand;
    bool m_appActive;
    State m_state;

    bool m_hasFix;
    PositionSample m_sample;
    double m_courseDeg;
    // Bounded debug counter only; the `who` strings themselves are dropped.
    int m_unbalancedReleases;
};

#endif // SAILTOILET_POSITIONSERVICE_H
