#pragma once
#include "processmodel.h"
#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QTimer>
#include <QString>
#include <QVariantList>
#include <QVector>

struct ProcStat {
    qint64 pid=0;QString name;QChar state;quint64 userTicks=0,systemTicks=0,startTime=0,virtualBytes=0; qint64 residentPages=0;
};

class SystemMonitor final : public QObject {
    Q_OBJECT
    Q_PROPERTY(double cpuPercent READ cpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(double memoryPercent READ memoryPercent NOTIFY metricsChanged)
    Q_PROPERTY(quint64 memoryUsed READ memoryUsed NOTIFY metricsChanged)
    Q_PROPERTY(quint64 memoryTotal READ memoryTotal NOTIFY metricsChanged)
    Q_PROPERTY(double diskRate READ diskRate NOTIFY metricsChanged)
    Q_PROPERTY(double networkRate READ networkRate NOTIFY metricsChanged)
    Q_PROPERTY(QVariantList cpuHistory READ cpuHistory NOTIFY historyChanged)
    Q_PROPERTY(QVariantList memoryHistory READ memoryHistory NOTIFY historyChanged)
    Q_PROPERTY(QVariantList diskHistory READ diskHistory NOTIFY historyChanged)
    Q_PROPERTY(QVariantList networkHistory READ networkHistory NOTIFY historyChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
public:
    explicit SystemMonitor(ProcessModel *processes,QObject *parent=nullptr);
    double cpuPercent()const;double memoryPercent()const;quint64 memoryUsed()const;quint64 memoryTotal()const;double diskRate()const;double networkRate()const;QVariantList cpuHistory()const;QVariantList memoryHistory()const;QVariantList diskHistory()const;QVariantList networkHistory()const;bool active()const;
    void setActive(bool active);
    Q_INVOKABLE void sampleNow();
    Q_INVOKABLE bool terminateProcess(qint64 pid,quint64 startTime);
    Q_INVOKABLE bool forceKill(qint64 pid,quint64 startTime);
    Q_INVOKABLE void cancelEscalation();
    static bool parseStat(const QString &line,ProcStat *result,QString *error=nullptr);
    static bool parseUid(const QString &status,quint32 *uid);
    static bool parseCpuLine(const QString &line,quint64 *total,quint64 *idle);
    static bool parseMemInfo(const QString &text,quint64 *totalBytes,quint64 *availableBytes);
signals:
    void metricsChanged();void historyChanged();void activeChanged();void notice(const QString &message);void forceKillAvailable(qint64 pid,quint64 startTime,const QString &name);
private:
    struct PreviousProcess {quint64 ticks=0,start=0;};
    static bool readProcStat(qint64 pid,ProcStat *stat);static bool readUid(qint64 pid,quint32 *uid);static quint64 readDiskSectors();static quint64 readNetworkBytes();static void appendHistory(QVariantList &list,double value);
    void sampleProcesses(quint64 totalDelta);
    ProcessModel *m_processes;QTimer m_timer,m_escalation;QElapsedTimer m_clock;bool m_active=false;
    double m_cpu=0,m_memory=0,m_disk=0,m_network=0;quint64 m_memoryUsed=0,m_memoryTotal=0,m_totalTicks=0,m_idleTicks=0,m_diskBytes=0,m_networkBytes=0;
    QVariantList m_cpuHistory,m_memoryHistory,m_diskHistory,m_networkHistory;
    QHash<qint64,PreviousProcess> m_previousProcesses;QHash<qint64,QString> m_names;
    qint64 m_pendingPid=-1;quint64 m_pendingStart=0;QString m_pendingName;
};
