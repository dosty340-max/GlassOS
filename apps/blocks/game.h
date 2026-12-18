#pragma once
#include <QAbstractListModel>
#include <QList>

// A 4x4 board: slide the tiles, equal ones join. The model lists the tiles on the board, so a tile
// keeps its delegate while it moves and QML can animate it.
class Game : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int score READ score NOTIFY changed)
    Q_PROPERTY(int best READ best NOTIFY changed)
    Q_PROPERTY(bool over READ over NOTIFY changed)
    Q_PROPERTY(bool won READ won NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
public:
    enum Direction { Left, Right, Up, Down };
    Q_ENUM(Direction)
    enum Role { Value = Qt::UserRole, Cell };
    static constexpr int Size = 4;

    explicit Game(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_tiles.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Value, "value"}, {Cell, "cell"}}; }

    int score() const { return m_score; }
    int best() const { return m_best; }
    bool over() const { return m_over; }
    bool won() const { return m_won; }
    bool canUndo() const { return !m_before.board.isEmpty(); }

    Q_INVOKABLE void restart();
    Q_INVOKABLE bool move(int direction); // false when nothing can slide that way
    Q_INVOKABLE void undo();

    QList<int> board() const;                              // 16 values, 0 is empty
    void setBoard(const QList<int> &values, int score = 0);
    void setBest(int best) { m_best = best; }

Q_SIGNALS:
    void changed();

private:
    struct Tile { int value; int cell; };
    struct State { QList<int> board; int score = 0; bool won = false; };
    void addTile();
    void update();

    QList<Tile> m_tiles;
    State m_before; // ponytail: one step of undo, a list of states if people want more
    int m_score = 0, m_best = 0;
    bool m_over = false, m_won = false;
};
