#include "game.h"
#include <QRandomGenerator>
#include <algorithm>

Game::Game(QObject *parent)
    : QAbstractListModel(parent)
{
    restart();
}

QVariant Game::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Tile &tile = m_tiles[index.row()];
    return role == Value ? tile.value : role == Cell ? tile.cell : QVariant();
}

QList<int> Game::board() const
{
    QList<int> values(Size * Size, 0);
    for (const Tile &tile : m_tiles)
        values[tile.cell] = tile.value;
    return values;
}

void Game::setBoard(const QList<int> &values, int score)
{
    beginResetModel();
    m_tiles.clear();
    for (int cell = 0; cell < Size * Size; ++cell)
        if (const int value = values.value(cell); value > 0)
            m_tiles << Tile{value, cell};
    endResetModel();
    m_score = score;
    m_before = {};
    update();
}

void Game::restart()
{
    m_won = false;
    setBoard({});
    addTile();
    addTile();
    update();
}

void Game::addTile()
{
    const QList<int> values = board();
    QList<int> empty;
    for (int cell = 0; cell < Size * Size; ++cell)
        if (!values[cell])
            empty << cell;
    if (empty.isEmpty())
        return;
    auto *random = QRandomGenerator::global();
    beginInsertRows({}, int(m_tiles.size()), int(m_tiles.size()));
    m_tiles << Tile{random->bounded(10) ? 2 : 4, empty[random->bounded(int(empty.size()))]};
    endInsertRows();
}

bool Game::move(int direction)
{
    if (direction < Left || direction > Down)
        return false;
    const State before{board(), m_score, m_won};
    const bool horizontal = direction == Left || direction == Right;
    const bool forward = direction == Left || direction == Up;
    bool moved = false;

    for (int line = 0; line < Size; ++line) {
        const auto cellAt = [&](int i) {
            const int along = forward ? i : Size - 1 - i;
            return horizontal ? line * Size + along : along * Size + line;
        };
        int target = 0;
        Tile *last = nullptr; // the tile a next equal one may join
        for (int i = 0; i < Size; ++i) {
            const auto it = std::ranges::find_if(m_tiles, [&](const Tile &t) { return t.value && t.cell == cellAt(i) && &t != last; });
            if (it == m_tiles.end())
                continue;
            if (last && last->value == it->value) {
                last->value *= 2;
                m_score += last->value;
                m_won = m_won || last->value == 2048;
                it->value = 0; // removed below
                last = nullptr;
                moved = true;
            } else {
                moved = moved || it->cell != cellAt(target);
                it->cell = cellAt(target++);
                last = &*it;
            }
        }
    }
    if (!moved)
        return false;

    for (int row = int(m_tiles.size()) - 1; row >= 0; --row) {
        if (m_tiles[row].value)
            continue;
        beginRemoveRows({}, row, row);
        m_tiles.removeAt(row);
        endRemoveRows();
    }
    Q_EMIT dataChanged(index(0), index(int(m_tiles.size()) - 1), {Value, Cell});
    m_before = before;
    addTile();
    update();
    return true;
}

void Game::undo()
{
    if (!canUndo())
        return;
    const State state = m_before;
    m_won = state.won;
    setBoard(state.board, state.score);
}

void Game::update()
{
    m_best = std::max(m_best, m_score);
    const QList<int> values = board();
    m_over = !values.contains(0);
    for (int cell = 0; m_over && cell < Size * Size; ++cell) {
        const bool right = cell % Size < Size - 1 && values[cell] == values[cell + 1];
        const bool below = cell < Size * (Size - 1) && values[cell] == values[cell + Size];
        m_over = !right && !below;
    }
    Q_EMIT changed();
}
