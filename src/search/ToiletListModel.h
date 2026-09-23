#ifndef SAILTOILET_TOILETLISTMODEL_H
#define SAILTOILET_TOILETLISTMODEL_H

// ToiletListModel — QML singleton "ToiletModel" in harbour.sailtoilet 1.0.
//
// Owns two vectors:
//   candidates    every cached record within `radius` of the true centre,
//                 delivered by StorageWorker::candidatesLoaded (already
//                 sorted and truncated to 2000 by ToiletStore)
//   visible       candidates after the four filters, sorted by distance
//
// Rebuilding `visible` is O(n log n) over at most 2000 rows on the GUI
// thread — well under a frame. OpeningHours::evaluate() runs here (it is
// microseconds per row); OpeningHours::parse() runs on the storage worker.
//
// Tri-state: an absent tag is Unknown, never No. FactBadge renders Unknown
// with its own outline style rather than the "no" glyph. A filter that is
// switched on keeps a row only if the fact is positively confirmed:
// wheelchair=yes ("limited" is excluded), changing_table=yes,
// feeState=FeeFree, openState=OpenNow. Filters AND together; the logic is
// in rowPassesFilters().
//
// get() and rowFor() validate their arguments; get(-1) and get(1e9) return
// {"valid": false} rather than reading out of bounds.

#include "../data/ToiletRecord.h"
#include "OpeningHours.h"

#include <QAbstractListModel>
#include <QHash>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

class ToiletListModel : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int candidateCount READ candidateCount NOTIFY candidateCountChanged)
    Q_PROPERTY(int activeFilterCount READ activeFilterCount NOTIFY filtersChanged)
    Q_PROPERTY(QStringList activeFilterNames READ activeFilterNames NOTIFY filtersChanged)
    Q_PROPERTY(bool truncated READ truncated NOTIFY candidateCountChanged)

public:
    enum FeeState        { FeeUnknown = 0, FeeFree = 1, FeeCharged = 2 };
    Q_ENUM(FeeState)
    enum WheelchairState { WheelchairUnknown = 0, WheelchairYes = 1, WheelchairLimited = 2, WheelchairNo = 3 };
    Q_ENUM(WheelchairState)
    enum TriState        { TriUnknown = 0, TriYes = 1, TriNo = 2 };
    Q_ENUM(TriState)
    enum OpenState       { OpenUnknown = 0, OpenNow = 1, ClosedNow = 2 };
    Q_ENUM(OpenState)

    enum Roles {
        OsmTypeRole = Qt::UserRole + 1,
        OsmIdRole,
        LatRole,
        LonRole,
        LabelRole,
        DistanceMRole,
        BearingDegRole,
        FeeStateRole,
        WheelchairStateRole,
        ChangingTableStateRole,
        UnisexStateRole,
        OpenStateRole,
        HasOpeningHoursRole,
        IsCoarseDistanceRole
    };

    explicit ToiletListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const;
    int candidateCount() const;
    int activeFilterCount() const;
    QStringList activeFilterNames() const;
    bool truncated() const;

    // Full record for DetailPage. The key set is fixed and exhaustive; an
    // out-of-range row returns exactly {"valid": false}.
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int rowFor(const QString &osmType, qint64 osmId) const;
    Q_INVOKABLE void clearFilters();

    // Called by SearchController (GUI thread) when a candidate load lands.
    void setCandidates(const QVector<ToiletRecord> &records,
                       const QVector<OpeningHours::RuleSet> &hours,
                       bool truncated = false);
    // Labels always; order only when `resort` (the caller defers resort
    // while the list is flicking, so rows never jump under a finger).
    void updateReference(double lat, double lon, bool resort);
    void setReferenceAccuracy(double accuracyM);
    // Map-centre searches only: the device's own last fix, so the detail
    // page can say how far a toilet is from YOU as well as from the map
    // centre the list is sorted by. It never moves the sort or the list's
    // distance roles; it only feeds get()'s deviceDistanceM/deviceBearingDeg.
    // Plain methods, not meta-methods, so QML cannot call them.
    void setDeviceReference(double lat, double lon, double accuracyM);
    void clearDeviceReference();
    // Below this movement a new device fix does not re-notify the rows.
    static const int kDeviceRenotifyM = 10;
    // ClockService minute tick: re-evaluates openState for every row.
    void setNow(qint64 utc);
    void clear();

    static const int kMaxCandidates = 2000;
    // Above this accuracy the distance label is flagged coarse.
    static const int kCoarseAccuracyM = 100;

    // Plain public C++ methods, neither slots nor Q_INVOKABLE, so QML cannot
    // call ToiletModel.setFilterFree(true) by name. SearchController (which
    // mirrors AppSettings.filter*) and the unit tests call them by pointer.
    // The public meta-method set stays: get, rowFor, clearFilters.
    void setFilterWheelchair(bool on);
    void setFilterChangingTable(bool on);
    void setFilterFree(bool on);
    void setFilterOpenNow(bool on);

signals:
    void countChanged();
    void candidateCountChanged();
    void filtersChanged();
    // For CoverController: the visible list was rebuilt from scratch.
    void listRebuilt();

private:
    struct Entry {
        ToiletRecord record;
        OpeningHours::RuleSet hours;
        double distanceM = 0.0;
        double bearingDeg = 0.0;
        int feeState = FeeUnknown;
        int wheelchairState = WheelchairUnknown;
        int changingTableState = TriUnknown;
        int unisexState = TriUnknown;
        int openState = OpenUnknown;
        QString label;
    };

    void rebuild();
    void recomputeGeometry();
    void recomputeOpenState();
    bool rowPassesFilters(const Entry &e) const;
    static int feeStateFor(const ToiletRecord &r);
    static int wheelchairStateFor(const ToiletRecord &r);
    static int triStateFor(const QString &value);
    static QString labelFor(const ToiletRecord &r);

    QVector<Entry> m_candidates;
    QVector<int> m_visible;          // indices into m_candidates
    bool m_truncated;

    bool m_hasReference;
    double m_refLat;
    double m_refLon;
    double m_refAccuracyM;
    bool m_hasDeviceRef;
    double m_devLat;
    double m_devLon;
    double m_devAccuracyM;
    // Where the rows were last re-notified from: the 10 m test is measured
    // from here, not from the previous fix, or a walk in small steps would
    // never re-notify.
    double m_devNotifiedLat;
    double m_devNotifiedLon;
    qint64 m_nowUtc;

    bool m_filterWheelchair;
    bool m_filterChangingTable;
    bool m_filterFree;
    bool m_filterOpenNow;
};

#endif // SAILTOILET_TOILETLISTMODEL_H
