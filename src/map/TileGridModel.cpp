#include "TileGridModel.h"

#include <QSet>

#include "TileProvider.h"

TileGridModel::TileGridModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TileGridModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_cells.size();
}

QString TileGridModel::keyFor(const Cell &c)
{
    return QString::number(c.z) + QLatin1Char('/')
         + QString::number(c.x) + QLatin1Char('/')
         + QString::number(c.y);
}

QString TileGridModel::sourceFor(const Cell &c)
{
    // Assembled from ints only, so it always matches the provider's
    // anchored z/x/y pattern.
    return QStringLiteral("image://sailtoilet-tiles/") + keyFor(c);
}

QVariant TileGridModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_cells.size()) {
        return QVariant();
    }
    const Cell &c = m_cells.at(index.row());
    switch (role) {
    case TileZRole: return c.z;
    case TileXRole: return c.x;
    case TileYRole: return c.y;
    case PixelXRole: return c.x * TileProvider::kTileSize;
    case PixelYRole: return c.y * TileProvider::kTileSize;
    case SourceUrlRole: return sourceFor(c);
    default: return QVariant();
    }
}

QHash<int, QByteArray> TileGridModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles.insert(TileZRole, "tileZ");
    roles.insert(TileXRole, "tileX");
    roles.insert(TileYRole, "tileY");
    roles.insert(PixelXRole, "pixelX");
    roles.insert(PixelYRole, "pixelY");
    roles.insert(SourceUrlRole, "sourceUrl");
    return roles;
}

void TileGridModel::setTiles(const QVector<Cell> &cells)
{
    QSet<QString> newKeys;
    newKeys.reserve(cells.size());
    for (int i = 0; i < cells.size(); ++i) {
        newKeys.insert(keyFor(cells.at(i)));
    }

    for (int i = m_cells.size() - 1; i >= 0; --i) {
        if (!newKeys.contains(keyFor(m_cells.at(i)))) {
            beginRemoveRows(QModelIndex(), i, i);
            m_cells.removeAt(i);
            endRemoveRows();
        }
    }

    QSet<QString> existingKeys;
    existingKeys.reserve(m_cells.size());
    for (int i = 0; i < m_cells.size(); ++i) {
        existingKeys.insert(keyFor(m_cells.at(i)));
    }

    for (int i = 0; i < cells.size(); ++i) {
        const Cell &c = cells.at(i);
        const QString k = keyFor(c);
        if (!existingKeys.contains(k)) {
            const int row = m_cells.size();
            beginInsertRows(QModelIndex(), row, row);
            m_cells.append(c);
            endInsertRows();
            existingKeys.insert(k);
        }
    }
}
