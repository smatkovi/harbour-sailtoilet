#include "ToiletListModel.h"

#include "../geo/GeoMath.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>

namespace {

QString lc(const QString &s)
{
    return s.trimmed().toLower();
}

} // namespace

const int ToiletListModel::kMaxCandidates;
const int ToiletListModel::kCoarseAccuracyM;

ToiletListModel::ToiletListModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_truncated(false)
    , m_hasReference(false)
    , m_refLat(0.0)
    , m_refLon(0.0)
    , m_refAccuracyM(qQNaN())
    , m_hasDeviceRef(false)
    , m_devLat(0.0)
    , m_devLon(0.0)
    , m_devAccuracyM(qQNaN())
    , m_devNotifiedLat(0.0)
    , m_devNotifiedLon(0.0)
    , m_nowUtc(0)
    , m_filterWheelchair(false)
    , m_filterChangingTable(false)
    , m_filterFree(false)
    , m_filterOpenNow(false)
{
}

// ---------------------------------------------------------------------------
// tag -> tri-state mapping. Absence is always Unknown.
// ---------------------------------------------------------------------------

int ToiletListModel::triStateFor(const QString &value)
{
    const QString v = lc(value);
    if (v.isEmpty()) {
        return TriUnknown;
    }
    if (v == QLatin1String("yes")) {
        return TriYes;
    }
    if (v == QLatin1String("no")) {
        return TriNo;
    }
    // "limited", "designated", "seasonal", free text: not a confirmed yes
    // and not a confirmed no.
    return TriUnknown;
}

int ToiletListModel::feeStateFor(const ToiletRecord &r)
{
    const QString fee = lc(r.fee);
    if (fee == QLatin1String("no") || fee == QLatin1String("free")) {
        return FeeFree;
    }
    if (fee == QLatin1String("yes")) {
        return FeeCharged;
    }
    // A recorded price means someone pays, whatever `fee` says. Erring
    // towards Charged can only ever cost the user a row in the "free"
    // filter; erring towards Free sends them to a turnstile with no coins.
    if (!r.charge.trimmed().isEmpty()) {
        return FeeCharged;
    }
    return FeeUnknown;
}

int ToiletListModel::wheelchairStateFor(const ToiletRecord &r)
{
    const QString v = lc(r.wheelchair);
    if (v == QLatin1String("yes")) {
        return WheelchairYes;
    }
    if (v == QLatin1String("limited")) {
        return WheelchairLimited;
    }
    if (v == QLatin1String("no")) {
        return WheelchairNo;
    }
    return WheelchairUnknown;
}

QString ToiletListModel::labelFor(const ToiletRecord &r)
{
    // Fallback chain for the list label. The strings are already sanitised;
    // the model never concatenates a record value into a translated
    // sentence ("Operated by ..." is a UI concern).
    if (!r.name.trimmed().isEmpty()) {
        return r.name;
    }
    if (!r.operatorName.trimmed().isEmpty()) {
        return r.operatorName;
    }
    return tr("Public toilet");
}

// ---------------------------------------------------------------------------
// QAbstractListModel
// ---------------------------------------------------------------------------

int ToiletListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visible.size();
}

QHash<int, QByteArray> ToiletListModel::roleNames() const
{
    QHash<int, QByteArray> r;
    r.insert(OsmTypeRole, "osmType");
    r.insert(OsmIdRole, "osmId");
    r.insert(LatRole, "lat");
    r.insert(LonRole, "lon");
    r.insert(LabelRole, "label");
    r.insert(DistanceMRole, "distanceM");
    r.insert(BearingDegRole, "bearingDeg");
    r.insert(FeeStateRole, "feeState");
    r.insert(WheelchairStateRole, "wheelchairState");
    r.insert(ChangingTableStateRole, "changingTableState");
    r.insert(UnisexStateRole, "unisexState");
    r.insert(OpenStateRole, "openState");
    r.insert(HasOpeningHoursRole, "hasOpeningHours");
    r.insert(IsCoarseDistanceRole, "isCoarseDistance");
    return r;
}

QVariant ToiletListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visible.size()) {
        return QVariant();
    }
    const Entry &e = m_candidates.at(m_visible.at(index.row()));
    switch (role) {
    case OsmTypeRole:            return e.record.osmType;
    case OsmIdRole:              return QVariant::fromValue(e.record.osmId);
    case LatRole:                return e.record.lat;
    case LonRole:                return e.record.lon;
    case LabelRole:              return e.label;
    case DistanceMRole:          return m_hasReference ? e.distanceM : -1.0;
    case BearingDegRole:         return m_hasReference ? e.bearingDeg : -1.0;
    case FeeStateRole:           return e.feeState;
    case WheelchairStateRole:    return e.wheelchairState;
    case ChangingTableStateRole: return e.changingTableState;
    case UnisexStateRole:        return e.unisexState;
    case OpenStateRole:          return e.openState;
    case HasOpeningHoursRole:    return !e.record.openingHours.trimmed().isEmpty();
    case IsCoarseDistanceRole:
        return std::isfinite(m_refAccuracyM) && m_refAccuracyM > double(kCoarseAccuracyM);
    default:                     return QVariant();
    }
}

int ToiletListModel::count() const           { return m_visible.size(); }
int ToiletListModel::candidateCount() const  { return m_candidates.size(); }
bool ToiletListModel::truncated() const      { return m_truncated; }

int ToiletListModel::activeFilterCount() const
{
    return (m_filterWheelchair ? 1 : 0) + (m_filterChangingTable ? 1 : 0)
         + (m_filterFree ? 1 : 0) + (m_filterOpenNow ? 1 : 0);
}

QStringList ToiletListModel::activeFilterNames() const
{
    QStringList names;
    if (m_filterWheelchair)    names << tr("Wheelchair");
    if (m_filterChangingTable) names << tr("Changing table");
    if (m_filterFree)          names << tr("Free");
    if (m_filterOpenNow)       names << tr("Open now");
    return names;
}

// ---------------------------------------------------------------------------
// filters, in exactly one place
// ---------------------------------------------------------------------------

bool ToiletListModel::rowPassesFilters(const Entry &e) const
{
    // A switched-on filter keeps a row only if the fact is positively
    // confirmed. Unknown is excluded; "limited" is not confirmed accessible
    // (the filter UI says "Only confirmed accessible"). Filters AND.
    if (m_filterWheelchair && e.wheelchairState != WheelchairYes) {
        return false;
    }
    if (m_filterChangingTable && e.changingTableState != TriYes) {
        return false;
    }
    if (m_filterFree && e.feeState != FeeFree) {
        return false;
    }
    if (m_filterOpenNow && e.openState != OpenNow) {
        return false;
    }
    return true;
}

void ToiletListModel::setFilterWheelchair(bool on)
{
    if (m_filterWheelchair == on) return;
    m_filterWheelchair = on;
    emit filtersChanged();
    rebuild();
}

void ToiletListModel::setFilterChangingTable(bool on)
{
    if (m_filterChangingTable == on) return;
    m_filterChangingTable = on;
    emit filtersChanged();
    rebuild();
}

void ToiletListModel::setFilterFree(bool on)
{
    if (m_filterFree == on) return;
    m_filterFree = on;
    emit filtersChanged();
    rebuild();
}

void ToiletListModel::setFilterOpenNow(bool on)
{
    if (m_filterOpenNow == on) return;
    m_filterOpenNow = on;
    emit filtersChanged();
    rebuild();
}

void ToiletListModel::clearFilters()
{
    if (activeFilterCount() == 0) return;
    m_filterWheelchair = false;
    m_filterChangingTable = false;
    m_filterFree = false;
    m_filterOpenNow = false;
    emit filtersChanged();
    rebuild();
}

// ---------------------------------------------------------------------------
// content
//
// There are three beginResetModel()/endResetModel() pairs below; each says
// what its reset signals. A Qt-internal "DelegateModel::cancel: index out
// range" warning can appear when a search replaces the result set: it comes
// from the SilicaListView's implicit delegate model, not from app code, and
// is deliberately not suppressed.
// ---------------------------------------------------------------------------

void ToiletListModel::setCandidates(const QVector<ToiletRecord> &records,
                                    const QVector<OpeningHours::RuleSet> &hours,
                                    bool truncatedFlag)
{
    QVector<Entry> entries;
    const int n = qMin(records.size(), kMaxCandidates);
    entries.reserve(n);
    for (int i = 0; i < n; ++i) {
        Entry e;
        e.record = records.at(i);
        if (i < hours.size()) {
            e.hours = hours.at(i);
        }
        e.feeState = feeStateFor(e.record);
        e.wheelchairState = wheelchairStateFor(e.record);
        e.changingTableState = triStateFor(e.record.changingTable);
        e.unisexState = triStateFor(e.record.unisex);
        e.label = labelFor(e.record);
        entries.append(e);
    }

    // Reset 1 of 3: a new result set. m_candidates is replaced by value;
    // no row identity is carried over, so a full reset is the only true
    // signal. Everything below is recomputed from scratch.
    beginResetModel();
    m_candidates = entries;
    m_truncated = truncatedFlag || records.size() > kMaxCandidates;
    recomputeGeometry();
    recomputeOpenState();
    // Build the visible ordering in place (we are already inside a reset).
    m_visible.clear();
    m_visible.reserve(m_candidates.size());
    for (int i = 0; i < m_candidates.size(); ++i) {
        if (rowPassesFilters(m_candidates.at(i))) {
            m_visible.append(i);
        }
    }
    if (m_hasReference) {
        const QVector<Entry> &c = m_candidates;
        std::stable_sort(m_visible.begin(), m_visible.end(),
                         [&c](int a, int b) { return c.at(a).distanceM < c.at(b).distanceM; });
    }
    endResetModel();

    emit countChanged();
    emit candidateCountChanged();
    emit listRebuilt();
}

void ToiletListModel::clear()
{
    // Reset 2 of 3: every row is removed (cache clear, "Clear all data").
    // The guard below skips the signal when there was nothing to remove.
    if (m_candidates.isEmpty() && m_visible.isEmpty()) {
        return;
    }
    beginResetModel();
    m_candidates.clear();
    m_visible.clear();
    m_truncated = false;
    endResetModel();
    emit countChanged();
    emit candidateCountChanged();
    emit listRebuilt();
}

void ToiletListModel::recomputeGeometry()
{
    for (int i = 0; i < m_candidates.size(); ++i) {
        Entry &e = m_candidates[i];
        if (!m_hasReference) {
            e.distanceM = 0.0;
            e.bearingDeg = 0.0;
            continue;
        }
        e.distanceM = GeoMath::haversineMetres(m_refLat, m_refLon, e.record.lat, e.record.lon);
        // North-referenced only; there is no compass in this app.
        e.bearingDeg = GeoMath::bearingDegrees(m_refLat, m_refLon, e.record.lat, e.record.lon);
    }
}

void ToiletListModel::recomputeOpenState()
{
    const QDateTime localNow = m_nowUtc > 0
            ? QDateTime::fromMSecsSinceEpoch(m_nowUtc * 1000LL)
            : QDateTime::currentDateTime();
    for (int i = 0; i < m_candidates.size(); ++i) {
        Entry &e = m_candidates[i];
        switch (OpeningHours::evaluate(e.hours, localNow)) {
        case OpeningHours::Open:   e.openState = OpenNow; break;
        case OpeningHours::Closed: e.openState = ClosedNow; break;
        default:                   e.openState = OpenUnknown; break;
        }
    }
}

void ToiletListModel::rebuild()
{
    // Reset 3 of 3: only the projection changed (filter change, re-sort,
    // or a minute tick moving a row across the open-now filter).
    // m_candidates is untouched, so a reset is stronger than needed, but it
    // guarantees every visible index addresses a live entry and the ordering
    // is never observed mid-update. The equality guard below avoids firing
    // when nothing moved. tst_toiletlistmodel's
    // interleavedUpdateReferenceAndSetCandidates*() cases pin the invariant
    // a finer signal would have to keep.
    QVector<int> next;
    next.reserve(m_candidates.size());
    for (int i = 0; i < m_candidates.size(); ++i) {
        if (rowPassesFilters(m_candidates.at(i))) {
            next.append(i);
        }
    }
    if (m_hasReference) {
        const QVector<Entry> &c = m_candidates;
        std::stable_sort(next.begin(), next.end(),
                         [&c](int a, int b) { return c.at(a).distanceM < c.at(b).distanceM; });
    }
    if (next == m_visible) {
        return;
    }
    beginResetModel();
    m_visible = next;
    endResetModel();
    emit countChanged();
    emit listRebuilt();
}

void ToiletListModel::updateReference(double lat, double lon, bool resort)
{
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return;
    }
    m_hasReference = true;
    m_refLat = lat;
    m_refLon = lon;
    recomputeGeometry();

    if (resort) {
        // rebuild() is a no-op when the order is unchanged, so a re-sort
        // that does not actually move anything costs no model reset and no
        // scroll-position loss.
        rebuild();
    }

    if (!m_visible.isEmpty()) {
        QVector<int> roles;
        roles << DistanceMRole << BearingDegRole << IsCoarseDistanceRole;
        emit dataChanged(index(0, 0), index(m_visible.size() - 1, 0), roles);
    }
}

void ToiletListModel::setReferenceAccuracy(double accuracyM)
{
    const bool wasCoarse = std::isfinite(m_refAccuracyM) && m_refAccuracyM > double(kCoarseAccuracyM);
    m_refAccuracyM = accuracyM;
    const bool isCoarse = std::isfinite(m_refAccuracyM) && m_refAccuracyM > double(kCoarseAccuracyM);
    if (wasCoarse != isCoarse && !m_visible.isEmpty()) {
        QVector<int> roles;
        roles << IsCoarseDistanceRole;
        emit dataChanged(index(0, 0), index(m_visible.size() - 1, 0), roles);
    }
}

void ToiletListModel::setDeviceReference(double lat, double lon, double accuracyM)
{
    if (!std::isfinite(lat) || !std::isfinite(lon)
        || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        return;
    }
    const bool wasCoarse = std::isfinite(m_devAccuracyM) && m_devAccuracyM > double(kCoarseAccuracyM);
    const bool isCoarse = std::isfinite(accuracyM) && accuracyM > double(kCoarseAccuracyM);
    const bool renotify = !m_hasDeviceRef || wasCoarse != isCoarse
            || GeoMath::haversineMetres(m_devNotifiedLat, m_devNotifiedLon, lat, lon)
               >= double(kDeviceRenotifyM);
    m_hasDeviceRef = true;
    m_devLat = lat;
    m_devLon = lon;
    m_devAccuracyM = accuracyM;
    if (renotify) {
        m_devNotifiedLat = lat;
        m_devNotifiedLon = lon;
    }
    // No role carries the device distance (the list shows the sort
    // reference's), so the rows are re-notified with an empty role list:
    // DetailPage reloads on dataChanged and reads get().
    if (renotify && !m_visible.isEmpty()) {
        emit dataChanged(index(0, 0), index(m_visible.size() - 1, 0));
    }
}

void ToiletListModel::clearDeviceReference()
{
    if (!m_hasDeviceRef) {
        return;
    }
    m_hasDeviceRef = false;
    m_devAccuracyM = qQNaN();
    if (!m_visible.isEmpty()) {
        emit dataChanged(index(0, 0), index(m_visible.size() - 1, 0));
    }
}

void ToiletListModel::setNow(qint64 utc)
{
    if (utc == m_nowUtc) {
        return;
    }
    m_nowUtc = utc;
    recomputeOpenState();
    if (!m_visible.isEmpty()) {
        QVector<int> roles;
        roles << OpenStateRole;
        emit dataChanged(index(0, 0), index(m_visible.size() - 1, 0), roles);
    }
    if (m_filterOpenNow) {
        rebuild();      // a row that just closed must leave the filtered list
    }
}

// ---------------------------------------------------------------------------
// invokables (arguments validated)
// ---------------------------------------------------------------------------

QVariantMap ToiletListModel::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_visible.size()) {
        // Exactly one key. DetailPage checks `valid` before anything else.
        m.insert(QStringLiteral("valid"), false);
        return m;
    }
    const Entry &e = m_candidates.at(m_visible.at(row));
    const ToiletRecord &r = e.record;

    m.insert(QStringLiteral("valid"), true);
    m.insert(QStringLiteral("osmType"), r.osmType);
    m.insert(QStringLiteral("osmId"), QVariant::fromValue(r.osmId));
    m.insert(QStringLiteral("lat"), r.lat);
    m.insert(QStringLiteral("lon"), r.lon);
    m.insert(QStringLiteral("label"), e.label);
    m.insert(QStringLiteral("name"), r.name);
    m.insert(QStringLiteral("operatorName"), r.operatorName);
    m.insert(QStringLiteral("description"), r.description);
    m.insert(QStringLiteral("fee"), r.fee);
    m.insert(QStringLiteral("charge"), r.charge);
    m.insert(QStringLiteral("feeState"), e.feeState);
    m.insert(QStringLiteral("openingHours"), r.openingHours);
    m.insert(QStringLiteral("openState"), e.openState);
    m.insert(QStringLiteral("hasOpeningHours"), !r.openingHours.trimmed().isEmpty());
    // "Open at every instant", decided at parse time; evaluate() answers
    // Open for it without reading a clock, so the cover may render it with
    // no timer. Not a role: the list already says Open via openState.
    m.insert(QStringLiteral("alwaysOpen"), e.hours.parsed && e.hours.always);
    m.insert(QStringLiteral("access"), r.access);
    m.insert(QStringLiteral("wheelchair"), r.wheelchair);
    m.insert(QStringLiteral("wheelchairState"), e.wheelchairState);
    m.insert(QStringLiteral("changingTable"), r.changingTable);
    m.insert(QStringLiteral("changingTableState"), e.changingTableState);
    m.insert(QStringLiteral("unisex"), r.unisex);
    m.insert(QStringLiteral("unisexState"), e.unisexState);
    m.insert(QStringLiteral("male"), r.male);
    m.insert(QStringLiteral("female"), r.female);
    m.insert(QStringLiteral("disposal"), r.disposal);
    m.insert(QStringLiteral("level"), r.level);
    m.insert(QStringLiteral("checkDate"), r.checkDate);
    m.insert(QStringLiteral("fetchedAtUtc"), QVariant::fromValue(r.fetchedAtUtc));
    m.insert(QStringLiteral("distanceM"), m_hasReference ? e.distanceM : -1.0);
    m.insert(QStringLiteral("bearingDeg"), m_hasReference ? e.bearingDeg : -1.0);
    m.insert(QStringLiteral("isCoarseDistance"),
             std::isfinite(m_refAccuracyM) && m_refAccuracyM > double(kCoarseAccuracyM));
    // Map-centre searches: the same toilet measured from the device.
    m.insert(QStringLiteral("hasDeviceDistance"), m_hasDeviceRef);
    m.insert(QStringLiteral("deviceDistanceM"), m_hasDeviceRef
             ? GeoMath::haversineMetres(m_devLat, m_devLon, r.lat, r.lon) : -1.0);
    m.insert(QStringLiteral("deviceBearingDeg"), m_hasDeviceRef
             ? GeoMath::bearingDegrees(m_devLat, m_devLon, r.lat, r.lon) : -1.0);
    m.insert(QStringLiteral("isCoarseDeviceDistance"),
             m_hasDeviceRef && std::isfinite(m_devAccuracyM)
             && m_devAccuracyM > double(kCoarseAccuracyM));
    return m;
}

int ToiletListModel::rowFor(const QString &osmType, qint64 osmId) const
{
    if (osmType.isEmpty() || osmId <= 0) {
        return -1;
    }
    for (int i = 0; i < m_visible.size(); ++i) {
        const ToiletRecord &r = m_candidates.at(m_visible.at(i)).record;
        if (r.osmId == osmId && r.osmType == osmType) {
            return i;
        }
    }
    return -1;
}
