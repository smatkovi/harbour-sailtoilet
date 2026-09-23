#ifndef SAILTOILET_TILEGRIDMODEL_H
#define SAILTOILET_TILEGRIDMODEL_H

// TileGridModel: QAbstractListModel of the currently visible tile set.
//
// Ported from harbour-sailtide (src/map/TileGridModel.{h,cpp}), MIT licensed,
// (c) 2025 the harbour-sailtide authors, retained per CON-05 / MIT-PKG-02:
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of this software ... THE SOFTWARE IS PROVIDED "AS IS", WITHOUT
//   WARRANTY OF ANY KIND. (Full MIT text in LICENSE / RELEASE_GATE.)
//
// MapController recomputes the set on every viewport change. It is exactly
// the tiles intersecting the viewport, at the current integer zoom only; nothing in the app enumerates tiles for an area, a
// zoom range or a route (tile usage policy: no bulk downloading). The z-1
// blur-fallback layer in QML re-reads this model; it adds no requests.
//
// pixelX/pixelY are world-pixel coordinates (tileX*256, tileY*256) at the
// current zoom, the same space MapController::screenX/screenY use for
// markers.
//
// sourceUrl is built from the three integers only, so no other string can
// reach an Image.source.
//
// setTiles() diffs against the previous set and emits minimal row
// inserts/removes (never a reset), so panning does not recreate the grid.

#include <QAbstractListModel>
#include <QHash>
#include <QString>
#include <QVector>

class TileGridModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role {
        TileZRole = Qt::UserRole + 1,
        TileXRole,
        TileYRole,
        PixelXRole,
        PixelYRole,
        SourceUrlRole
    };
    Q_ENUM(Role)

    struct Cell {
        Cell() : z(0), x(0), y(0) {}
        Cell(int z_, int x_, int y_) : z(z_), x(x_), y(y_) {}
        int z;
        int x;
        int y;
    };

    explicit TileGridModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setTiles(const QVector<Cell> &cells);

    // The single definition of a tile's key string, "z/x/y", shared by
    // TileLoader (dedupe) and TileImageProvider (parse) so they cannot drift.
    static QString keyFor(const Cell &c);

    // The image:// source string. Integers in, string out.
    static QString sourceFor(const Cell &c);

    // Read access for tests and for MapController's bookkeeping.
    const QVector<Cell> &cells() const { return m_cells; }

private:
    QVector<Cell> m_cells;
};

#endif // SAILTOILET_TILEGRIDMODEL_H
