#include "CoverController.h"

#include "../search/ToiletListModel.h"

const int CoverController::kCycleRows;

CoverController::CoverController(ToiletListModel *model, QObject *parent)
    : QObject(parent)
    , m_model(model)
    , m_coverRow(0)
{
    if (m_model) {
        connect(m_model, &ToiletListModel::listRebuilt, this, &CoverController::onListRebuilt);
        // A filter change or a re-sort also arrives as countChanged; clamp
        // so the cover can never point past the end of the visible list.
        connect(m_model, &ToiletListModel::countChanged, this, &CoverController::clampRow);
    }
}

int CoverController::coverRow() const
{
    return m_coverRow;
}

int CoverController::cycleCount() const
{
    if (!m_model) {
        return 0;
    }
    return qMin(m_model->count(), kCycleRows);
}

void CoverController::next()
{
    const int n = cycleCount();
    if (n <= 0) {
        if (m_coverRow != 0) {
            m_coverRow = 0;
            emit coverRowChanged();
        }
        return;
    }
    m_coverRow = (m_coverRow + 1) % n;
    emit coverRowChanged();
}

void CoverController::reset()
{
    if (m_coverRow == 0) {
        return;
    }
    m_coverRow = 0;
    emit coverRowChanged();
}

void CoverController::onListRebuilt()
{
    // Back to the nearest result whenever the model is rebuilt.
    reset();
}

void CoverController::clampRow()
{
    const int n = cycleCount();
    if (m_coverRow >= n) {
        m_coverRow = 0;
        emit coverRowChanged();
    }
}
