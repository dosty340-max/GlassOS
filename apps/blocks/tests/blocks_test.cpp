#include "game.h"
#include <cstdio>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static QList<int> row(const QList<int> &board, int line = 0) { return board.mid(line * 4, 4); }

int main()
{
    Game g;
    const auto set = [&](QList<int> line) { line.resize(16); g.setBoard(line); };
    // Rows below are filled with values that cannot move, so the new tile has to land in row 0 gaps
    const QList<int> wall{8, 16, 32, 64, 128, 256, 512, 1024, 8, 16, 32, 64};
    const auto full = [&](QList<int> line) { g.setBoard(line + wall); };

    full({2, 2, 4, 4});                                   // each tile joins once
    CHECK(g.move(Game::Left));
    CHECK(row(g.board()).mid(0, 2) == QList<int>({4, 8}));
    CHECK(g.score() == 12);

    full({2, 2, 2, 2});
    CHECK(g.move(Game::Right));
    CHECK(row(g.board()).mid(2, 2) == QList<int>({4, 4}));

    full({2, 2, 4, 128});                                 // a joined tile does not join again
    CHECK(g.move(Game::Left));
    CHECK(row(g.board()).mid(0, 3) == QList<int>({4, 4, 128}));
    CHECK(g.canUndo());
    g.undo();
    CHECK(row(g.board()) == QList<int>({2, 2, 4, 128}));
    CHECK(g.score() == 0 && !g.canUndo());

    set({2, 4, 2, 4});                                    // nothing slides: no new tile
    CHECK(!g.move(Game::Left));
    CHECK(g.rowCount() == 4);
    CHECK(!g.move(Game::Up));
    CHECK(g.move(Game::Down));
    CHECK(row(g.board(), 3) == QList<int>({2, 4, 2, 4}));

    g.setBoard({2, 4, 2, 4, 4, 2, 4, 2, 2, 4, 2, 4, 4, 2, 4, 2});
    CHECK(g.over());
    g.setBoard({2, 4, 2, 4, 4, 2, 4, 2, 2, 4, 2, 4, 4, 2, 4, 4});
    CHECK(!g.over());

    full({1024, 1024, 0, 0});
    CHECK(!g.won());
    g.move(Game::Left);
    CHECK(g.won());

    g.restart();
    CHECK(g.rowCount() == 2 && g.score() == 0 && !g.won() && g.best() >= 2048);
    for (int i = 0; i < 5000; ++i) {                      // random play keeps every tile in its own cell
        g.move(i * 7 % 4);
        int tiles = 0;
        for (int v : g.board()) tiles += v > 0;
        CHECK(tiles == g.rowCount());
        if (g.over()) g.restart();
    }
    return failures != 0;
}
