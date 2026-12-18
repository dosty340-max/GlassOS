#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace KWayland::Client { class PlasmaWindowManagement; class PlasmaWindow; }

// Installed applications plus the windows they have open.
class Apps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList dock READ dock NOTIFY dockChanged)           // pinned, then running
    Q_PROPERTY(QVariantMap windows READ windows NOTIFY windowsChanged)  // app id -> {count, active}
    Q_PROPERTY(QString activeName READ activeName NOTIFY windowsChanged)
public:
    explicit Apps(QObject *parent = nullptr);
    QStringList dock() const { return m_dock; }
    QVariantMap windows() const { return m_windows; }
    QString activeName() const { return m_activeName; }

    Q_INVOKABLE QVariantMap info(const QString &id) const; // {name, icon, hasIcon}
    Q_INVOKABLE void activate(const QString &id);          // launch, focus or minimize
    Q_INVOKABLE QVariantList all() const;                  // {id, name, search} of every visible app, by name
    Q_INVOKABLE void power(const QString &action);         // "reboot" or "poweroff"
    Q_INVOKABLE void toggleStart() { Q_EMIT startToggled(); }

Q_SIGNALS:
    void startToggled();
    void dockChanged();
    void windowsChanged();

private:
    void refresh();
    QList<KWayland::Client::PlasmaWindow *> windowsOf(const QString &id) const;

    KWayland::Client::PlasmaWindowManagement *m_wm = nullptr;
    QStringList m_dock;
    QVariantMap m_windows;
    QString m_activeName;
};
