#ifndef SAILTOILET_COVERCONTROLLER_H
#define SAILTOILET_COVERCONTROLLER_H

// CoverController: QML singleton "CoverController" in harbour.sailtoilet 1.0.
//
// Holds one integer: which of the nearest few visible rows the cover is
// showing. next() cycles the nearest kCycleRows (5) with wraparound; the
// index resets to 0 whenever ToiletListModel is rebuilt.
//
// By construction this class takes a ToiletListModel and nothing else, so
// the cover has no path to start positioning or issue a network request.
// The cover's bearing arrow uses the model's bearingDeg role.

#include <QObject>

class ToiletListModel;

class CoverController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int coverRow READ coverRow NOTIFY coverRowChanged)
    Q_PROPERTY(int cycleCount READ cycleCount NOTIFY coverRowChanged)

public:
    explicit CoverController(ToiletListModel *model, QObject *parent = nullptr);

    int coverRow() const;
    // How many rows next() actually cycles through right now:
    // min(model.count, kCycleRows). 0 when the list is empty.
    int cycleCount() const;

    Q_INVOKABLE void next();
    Q_INVOKABLE void reset();

    static const int kCycleRows = 5;

signals:
    void coverRowChanged();

private slots:
    void onListRebuilt();

private:
    void clampRow();

    ToiletListModel *m_model;      // not owned
    int m_coverRow;
};

#endif // SAILTOILET_COVERCONTROLLER_H
