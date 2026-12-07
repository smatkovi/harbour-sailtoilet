#include "NetworkPolicy.h"
#include "Endpoints.h"

#include <QDateTime>
#include <algorithm>

namespace {

// Overpass gets one slot because the query is expensive server-side and
// OverpassClient is single-flight; tiles get two per the OSMF tile policy.
const int kMaxOverpassInFlight = 1;
const int kMaxTileInFlight     = 2;
const int kMaxTotalInFlight    = 3;

// Circuit breaker.
const int    kOverpassWindowLimit = 60;
const qint64 kOverpassWindowMs    = 60LL * 60LL * 1000LL;   // 60 minutes

// The compile-time host allowlist, from Endpoints.h. Matched with
// operator==, never by suffix, prefix or wildcard.
inline QString tileHost()     { return QString::fromLatin1(Endpoints::kTileHostName); }

// Every Overpass instance the build knows about. The setting selects one by
// index, so this list -- not the setting -- bounds the host surface.
inline bool isOverpassHost(const QString &host)
{
    for (int i = 0; i < Endpoints::kOverpassCount; ++i) {
        if (host == QString::fromLatin1(Endpoints::kOverpassHostNames[i])) {
            return true;
        }
    }
    return false;
}

} // namespace

NetworkPolicy::NetworkPolicy()
    : m_networkAllowed(false)   // safe default: closed until AppGraph opens it
{
    m_inFlight[0] = 0;
    m_inFlight[1] = 0;
    m_uptime.start();
}

qint64 NetworkPolicy::nowMs() const
{
    if (m_clock) {
        return m_clock();
    }
    return m_uptime.elapsed();
}

bool NetworkPolicy::isHostAllowed(const QString &host)
{
    return isOverpassHost(host) || host == tileHost();
}

NetworkPolicy::Channel NetworkPolicy::channelForHost(const QString &host)
{
    if (host == tileHost()) {
        return TileChannel;
    }
    return OverpassChannel;   // kOverpassHostNames, and the don't-care case
                              // for a host admit() already rejected.
}

int NetworkPolicy::channelCap(Channel channel)
{
    switch (channel) {
    case OverpassChannel: return kMaxOverpassInFlight;
    case TileChannel:     return kMaxTileInFlight;
    }
    return 0;
}

int NetworkPolicy::totalCap() { return kMaxTotalInFlight; }

int NetworkPolicy::overpassWindowLimit() { return kOverpassWindowLimit; }

qint64 NetworkPolicy::overpassWindowMs() { return kOverpassWindowMs; }

int NetworkPolicy::inFlight(Channel channel) const
{
    return m_inFlight[static_cast<int>(channel)];
}

int NetworkPolicy::totalInFlight() const
{
    return m_inFlight[0] + m_inFlight[1];
}

// Decided on the QUrl, before NetworkAccess constructs a QNetworkRequest.
bool NetworkPolicy::urlPassesHostChecks(const QUrl &url)
{
    // Userinfo ("https://evil@overpass-api.de/") is never legitimate here and
    // misleads anyone reading the URL, so any is fatal.
    if (!url.userInfo().isEmpty() || !url.userName().isEmpty() || !url.password().isEmpty()) {
        return false;
    }

    // Explicit port: only the default 443 is acceptable. port(-1) is -1 when
    // the URL carries no port at all.
    const int port = url.port(-1);
    if (port != -1 && port != 443) {
        return false;
    }

    // A fragment is never meaningful in an API/tile request.
    if (url.hasFragment()) {
        return false;
    }

    // FullyEncoded gives the ACE (punycode) spelling of an IDN host, so a
    // Unicode confusable can never compare equal to an ASCII literal. It
    // also preserves a trailing dot, which therefore fails the comparison.
    const QString host = url.host(QUrl::FullyEncoded);
    if (host.isEmpty()) {
        return false;
    }
    // Reject anything but lowercase ASCII hostname characters, so a change
    // in QUrl's normalisation fails closed.
    for (int i = 0; i < host.size(); ++i) {
        const ushort u = host.at(i).unicode();
        const bool ok = (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')
                        || u == '.' || u == '-';
        if (!ok) {
            return false;
        }
    }
    return isHostAllowed(host);
}

NetworkPolicy::Verdict NetworkPolicy::admit(const QUrl &url, Channel channel, qint64 monotonicMs) const
{
    // Order matters only for diagnosis. Scheme and host come first so a wrong
    // destination is reported even while the gate is closed.
    if (!url.isValid() || url.isRelative()) {
        return BadScheme;
    }
    if (url.scheme() != QLatin1String("https")) {
        return BadScheme;
    }
    if (!urlPassesHostChecks(url)) {
        return BadHost;
    }
    if (channelForHost(url.host(QUrl::FullyEncoded)) != channel) {
        return ChannelMismatch;
    }
    if (!m_networkAllowed) {
        return GateClosed;
    }
    if (channel == OverpassChannel
        && overpassRequestsInWindow(monotonicMs) >= kOverpassWindowLimit) {
        return CircuitOpen;
    }
    if (m_inFlight[static_cast<int>(channel)] >= channelCap(channel)) {
        return ChannelBusy;
    }
    if (totalInFlight() >= kMaxTotalInFlight) {
        return TotalBusy;
    }
    return Admitted;
}

NetworkPolicy::Verdict NetworkPolicy::admit(const QUrl &url, Channel channel) const
{
    return admit(url, channel, nowMs());
}

void NetworkPolicy::noteStarted(Channel channel, qint64 monotonicMs)
{
    ++m_inFlight[static_cast<int>(channel)];
    if (channel == OverpassChannel) {
        m_overpassStarts.append(monotonicMs);
        // Prune here, the only mutating entry point, so the list stays
        // bounded and admit() can stay const.
        const qint64 cutoff = monotonicMs - kOverpassWindowMs;
        int drop = 0;
        while (drop < m_overpassStarts.size() && m_overpassStarts.at(drop) <= cutoff) {
            ++drop;
        }
        if (drop > 0) {
            m_overpassStarts.remove(0, drop);
        }
    }
}

void NetworkPolicy::noteStarted(Channel channel)
{
    noteStarted(channel, nowMs());
}

void NetworkPolicy::noteFinished(Channel channel)
{
    const int i = static_cast<int>(channel);
    m_inFlight[i] = std::max(0, m_inFlight[i] - 1);
}

int NetworkPolicy::overpassRequestsInWindow(qint64 monotonicMs) const
{
    // Entries are appended in ascending order, so the in-window suffix is
    // everything strictly newer than the cutoff. A request made exactly
    // windowMs ago has left the window.
    const qint64 cutoff = monotonicMs - kOverpassWindowMs;
    int first = 0;
    while (first < m_overpassStarts.size() && m_overpassStarts.at(first) <= cutoff) {
        ++first;
    }
    return m_overpassStarts.size() - first;
}

int NetworkPolicy::secondsUntilOverpassSlot(qint64 monotonicMs) const
{
    const qint64 cutoff = monotonicMs - kOverpassWindowMs;
    int first = 0;
    while (first < m_overpassStarts.size() && m_overpassStarts.at(first) <= cutoff) {
        ++first;
    }
    const int inWindow = m_overpassStarts.size() - first;
    if (inWindow < kOverpassWindowLimit) {
        return 0;
    }
    // The (inWindow - limit + 1)-th oldest in-window entry must age out
    // before a slot exists.
    const int idx = first + (inWindow - kOverpassWindowLimit);
    const qint64 freeAtMs = m_overpassStarts.at(idx) + kOverpassWindowMs;
    const qint64 deltaMs = freeAtMs - monotonicMs;
    if (deltaMs <= 0) {
        return 0;
    }
    return static_cast<int>((deltaMs + 999) / 1000);   // round up
}

int NetworkPolicy::secondsUntilOverpassSlot() const
{
    return secondsUntilOverpassSlot(nowMs());
}

qint64 NetworkPolicy::overpassRetryAvailableAtUtc(qint64 nowUtc) const
{
    const int secs = secondsUntilOverpassSlot();
    if (secs <= 0) {
        return 0;
    }
    return nowUtc + secs;
}

qint64 NetworkPolicy::overpassRetryAvailableAtUtc() const
{
    return overpassRetryAvailableAtUtc(QDateTime::currentMSecsSinceEpoch() / 1000);
}
