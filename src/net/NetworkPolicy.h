#ifndef SAILTOILET_NETWORKPOLICY_H
#define SAILTOILET_NETWORKPOLICY_H

// Portions of this file are derived from harbour-sailtide
// (src/net/NetworkPolicy.{h,cpp}), Copyright (c) the harbour-sailtide
// authors, MIT licensed. Retained per CON-05.
//
// NetworkPolicy: the app's outbound admission rules. A plain class with no
// I/O and an injectable clock, so every rule is unit-testable against a
// simulated timeline. NetworkAccess owns one instance and consults it at one
// point in get()/post(); there is no other admission decision in the app.
//
//  * Scheme: exactly "https".
//  * Host: equality against two compile-time names (Endpoints), compared on
//    QUrl::host(QUrl::FullyEncoded), never by prefix/suffix/wildcard. That is
//    the punycode form, so IDN look-alikes fail. No userinfo, no fragment,
//    port absent or 443.
//  * Each allowed host is reachable on exactly one channel, so an Overpass
//    request cannot use the tile channel's slots or vice versa.
//  * Foreground gate: when networkAllowed is false nothing is admitted, so
//    the cover page cannot originate traffic.
//  * Concurrency: Overpass <= 1, tiles <= 2, total <= 3.
//  * Circuit breaker: at most 60 Overpass requests per rolling 60 minutes,
//    in memory only. A bug net against runaway retries, not a quota.
//
// Limits use monotonic milliseconds only (an explicit argument or the
// setClock() clock), so moving the wall clock cannot reopen the breaker.

#include <QString>
#include <QUrl>
#include <QElapsedTimer>
#include <QVector>

#include <functional>

class NetworkPolicy
{
public:
    enum Channel { OverpassChannel, TileChannel };

    enum Verdict {
        Admitted,
        BadScheme,
        BadHost,          // not allowlisted, or userinfo/port/fragment abuse
        ChannelMismatch,
        GateClosed,
        ChannelBusy,
        TotalBusy,
        CircuitOpen       // rolling-window circuit breaker
    };

    // A monotonic millisecond source. Tests replace it; production uses the
    // QElapsedTimer started in the constructor.
    typedef std::function<qint64()> Clock;

    NetworkPolicy();

    // --- allowlist (static, no state) ----------------------------------
    static bool isHostAllowed(const QString &host);
    // Meaningful only when isHostAllowed(host); admit() checks the
    // allowlist first, so a non-allowlisted host never reaches this.
    static Channel channelForHost(const QString &host);

    // --- the single admission decision point ---------------------------
    Verdict admit(const QUrl &url, Channel channel, qint64 monotonicMs) const;
    Verdict admit(const QUrl &url, Channel channel) const;   // uses the clock

    // Call only after admit() returned Admitted and the request was issued:
    // bumps the in-flight count and, for Overpass, records the timestamp in
    // the breaker window.
    void noteStarted(Channel channel, qint64 monotonicMs);
    void noteStarted(Channel channel);
    void noteFinished(Channel channel);

    // --- foreground gate ----------------------------------------------
    void setNetworkAllowed(bool allowed) { m_networkAllowed = allowed; }
    bool networkAllowed() const { return m_networkAllowed; }

    // --- introspection (tests, and the SearchController countdown) ------
    int inFlight(Channel channel) const;
    int totalInFlight() const;
    static int channelCap(Channel channel);
    static int totalCap();

    // Circuit-breaker accessors.
    static int     overpassWindowLimit();     // 60
    static qint64  overpassWindowMs();        // 60 * 60 * 1000
    int overpassRequestsInWindow(qint64 monotonicMs) const;
    // 0 when a slot is free right now; otherwise whole seconds (rounded up)
    // until the oldest request leaves the rolling window.
    int secondsUntilOverpassSlot(qint64 monotonicMs) const;
    int secondsUntilOverpassSlot() const;
    // Unix seconds UTC at which the next Overpass slot opens; 0 when one is
    // free now. Wall time only because QML needs an absolute instant to count
    // down to; no limit is derived from it.
    qint64 overpassRetryAvailableAtUtc(qint64 nowUtc) const;
    qint64 overpassRetryAvailableAtUtc() const;

    // Test seam. Never called in production.
    void setClock(const Clock &clock) { m_clock = clock; }
    qint64 nowMs() const;

private:
    static bool urlPassesHostChecks(const QUrl &url);

    int m_inFlight[2];
    bool m_networkAllowed;
    QVector<qint64> m_overpassStarts;   // ascending monotonic ms, pruned in noteStarted
    QElapsedTimer m_uptime;
    Clock m_clock;
};

#endif // SAILTOILET_NETWORKPOLICY_H
