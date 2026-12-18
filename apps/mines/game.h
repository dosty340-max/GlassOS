#pragma once
#include <QAbstractListModel>
#include <QRandomGenerator>
#include <QTimer>
#include <QVariantMap>
#include <QVector>

class MinesGame final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int sizeIndex READ sizeIndex NOTIFY boardChanged)
    Q_PROPERTY(int rows READ rows NOTIFY boardChanged)
    Q_PROPERTY(int columns READ columns NOTIFY boardChanged)
    Q_PROPERTY(int mineCount READ mineCount NOTIFY boardChanged)
    Q_PROPERTY(int flagsLeft READ flagsLeft NOTIFY boardChanged)
    Q_PROPERTY(int revealedCount READ revealedCount NOTIFY boardChanged)
    Q_PROPERTY(int currentCell READ currentCell WRITE setCurrentCell NOTIFY currentCellChanged)
    Q_PROPERTY(int elapsedSeconds READ elapsedSeconds NOTIFY elapsedChanged)
    Q_PROPERTY(int bestTime READ bestTime NOTIFY bestTimeChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool won READ won NOTIFY stateChanged)
    Q_PROPERTY(bool lost READ lost NOTIFY stateChanged)
public:
    enum Role { CellIndexRole=Qt::UserRole+1, RevealedRole, FlaggedRole, MineRole, AdjacentRole };
    Q_ENUM(Role)
    explicit MinesGame(QObject *parent=nullptr);
    int rowCount(const QModelIndex &parent={})const override;
    QVariant data(const QModelIndex &index,int role)const override;
    QHash<int,QByteArray> roleNames()const override;
    int sizeIndex()const;int rows()const;int columns()const;int mineCount()const;int flagsLeft()const;int revealedCount()const;int currentCell()const;void setCurrentCell(int cell);int elapsedSeconds()const;int bestTime()const;bool running()const;bool won()const;bool lost()const;
    Q_INVOKABLE void newGame(int size=0);Q_INVOKABLE void openCell(int cell);Q_INVOKABLE void toggleFlag(int cell);Q_INVOKABLE void chord(int cell);Q_INVOKABLE void moveFocus(int dx,int dy);
    Q_INVOKABLE QVariantMap snapshot()const;Q_INVOKABLE bool restoreSnapshot(const QVariantMap &snapshot);
    Q_INVOKABLE QVariantList bestTimes()const;Q_INVOKABLE void setBestTimes(const QVariantList &times);
    Q_INVOKABLE bool mineAtForTest(int cell)const;
    static int adjacentMineCount(int row,int column,int rows,int columns,const QVector<int>&mines);
    static QVector<int> floodFill(int start,int rows,int columns,const QVector<int>&adjacent,const QVector<bool>&blocked);
signals:
    void boardChanged();void currentCellChanged();void elapsedChanged();void bestTimeChanged();void stateChanged();void gameFinished(bool won);
private:
    void placeMines(int safeCell);void revealArea(int start);void finish(bool didWin);void checkWin();void updateCell(int cell);void applyBestTime();
    int m_rows=9,m_columns=9,m_mineCount=10,m_flagsLeft=10,m_revealedCount=0,m_currentCell=0,m_elapsedSeconds=0,m_sizeIndex=0;
    int m_bestTimes[3]={0,0,0};bool m_placed=false,m_running=false,m_won=false,m_lost=false;
    QVector<bool> m_mines,m_revealed,m_flagged;QVector<int> m_adjacent;QRandomGenerator m_random{QRandomGenerator::securelySeeded()};QTimer m_clock;
};
