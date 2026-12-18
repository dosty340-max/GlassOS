#pragma once
#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>
#include <QVariant>

struct ProcessInfo {
    qint64 pid=0;
    quint64 startTime=0;
    quint64 cpuTicks=0;
    quint64 memoryBytes=0;
    quint32 uid=0;
    double cpuPercent=0;
    QString name;
    QString user;
};

class ProcessModel final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
public:
    enum Role { PidRole=Qt::UserRole+1,StartTimeRole,CpuRole,MemoryRole,UserRole,NameRole };
    Q_ENUM(Role)
    explicit ProcessModel(QObject *parent=nullptr);
    int rowCount(const QModelIndex &parent={})const override;
    int count()const;
    QVariant data(const QModelIndex &index,int role)const override;
    QHash<int,QByteArray> roleNames()const override;
    QString search()const;void setSearch(const QString &search);
    Q_INVOKABLE void sortBy(int column);
    void setProcesses(QVector<ProcessInfo> processes);
    const QVector<ProcessInfo> &processes()const;
signals:
    void countChanged();void searchChanged();void aboutToRefresh();void refreshed();
private:
    void rebuild();
    QVector<ProcessInfo> m_all,m_visible;QString m_search;int m_sortColumn=2;bool m_ascending=false;
};
