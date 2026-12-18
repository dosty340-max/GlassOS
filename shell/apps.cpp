#include "apps.h"
#include <KService>
#include <KWayland/Client/connection_thread.h>
#include <KWayland/Client/plasmawindowmanagement.h>
#include <KWayland/Client/registry.h>
#include <QCollator>
#include <QIcon>
#include <QProcess>
#include <algorithm>

using namespace KWayland::Client;
using namespace Qt::StringLiterals;

// ponytail: fixed pins until "Keep in Dock" writes to a config file (milestone 3)
static const QStringList Pinned{u"org.glassos.files"_s, u"chromium"_s, u"org.glassos.writer"_s, u"org.glassos.sheets"_s, u"org.glassos.photos"_s,
                                u"org.glassos.editor"_s, u"org.glassos.calculator"_s, u"org.glassos.blocks"_s, u"com.visualstudio.CodeOSS"_s, u"foot"_s};

static QString appIdOf(const PlasmaWindow *w)
{
    const KService::Ptr service = KService::serviceByDesktopName(w->appId());
    return service ? service->desktopEntryName() : w->appId();
}

Apps::Apps(QObject *parent)
    : QObject(parent)
{
    refresh();
    auto *connection = ConnectionThread::fromApplication(this);
    if (!connection)
        return;
    auto *registry = new Registry(this);
    registry->create(connection);
    connect(registry, &Registry::plasmaWindowManagementAnnounced, this, [this, registry](quint32 name, quint32 version) {
        m_wm = registry->createPlasmaWindowManagement(name, version, this);
        connect(m_wm, &PlasmaWindowManagement::windowCreated, this, [this](PlasmaWindow *w) {
            connect(w, &PlasmaWindow::activeChanged, this, &Apps::refresh);
            connect(w, &PlasmaWindow::appIdChanged, this, &Apps::refresh);
            connect(w, &PlasmaWindow::skipTaskbarChanged, this, &Apps::refresh);
            connect(w, &PlasmaWindow::unmapped, this, &Apps::refresh, Qt::QueuedConnection);
            connect(w, &QObject::destroyed, this, &Apps::refresh, Qt::QueuedConnection);
            refresh();
        });
    });
    registry->setup();
}

QList<PlasmaWindow *> Apps::windowsOf(const QString &id) const
{
    QList<PlasmaWindow *> result;
    if (m_wm)
        for (PlasmaWindow *w : m_wm->windows())
            if (!w->skipTaskbar() && appIdOf(w) == id)
                result << w;
    return result;
}

void Apps::refresh()
{
    QStringList dock;
    for (const QString &id : Pinned)
        if (KService::serviceByDesktopName(id))
            dock << id;

    QVariantMap windows;
    QString activeName;
    if (m_wm) {
        for (const PlasmaWindow *w : m_wm->windows()) {
            if (w->skipTaskbar() || w->appId().isEmpty())
                continue;
            const QString id = appIdOf(w);
            QVariantMap state = windows.value(id).toMap();
            state[u"count"_s] = state.value(u"count"_s).toInt() + 1;
            state[u"active"_s] = state.value(u"active"_s).toBool() || w->isActive();
            windows[id] = state;
            if (w->isActive())
                activeName = info(id).value(u"name"_s).toString();
            if (!dock.contains(id))
                dock << id;
        }
    }
    m_windows = windows;
    m_activeName = activeName;
    Q_EMIT windowsChanged();
    if (dock != m_dock) {
        m_dock = dock;
        Q_EMIT dockChanged();
    }
}

QVariantMap Apps::info(const QString &id) const
{
    if (id == u"start")
        return {{u"name"_s, tr("Start")}, {u"icon"_s, u"/usr/share/glassos/start.svg"_s}, {u"hasIcon"_s, true}};
    const KService::Ptr service = KService::serviceByDesktopName(id);
    const QString icon = service ? service->icon() : id;
    return {{u"name"_s, service ? service->name() : id},
            {u"icon"_s, icon},
            {u"hasIcon"_s, QIcon::hasThemeIcon(icon) || icon.startsWith(u'/')}};
}

QVariantList Apps::all() const
{
    KService::List services = KService::allServices();
    services.removeIf([](const KService::Ptr &s) { return !s->isApplication() || s->noDisplay() || s->exec().isEmpty() || !s->showInCurrentDesktop(); });
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(services, [&](const KService::Ptr &a, const KService::Ptr &b) { return collator.compare(a->name(), b->name()) < 0; });
    QVariantList result;
    for (const KService::Ptr &s : std::as_const(services)) {
        const QStringList text{s->name(), s->untranslatedName(), s->genericName(), s->comment(), s->keywords().join(u' ')};
        result << QVariantMap{{u"id"_s, s->desktopEntryName()}, {u"name"_s, s->name()}, {u"search"_s, text.join(u' ').toLower()}};
    }
    return result;
}

void Apps::power(const QString &action)
{
    if (action == u"reboot" || action == u"poweroff")
        QProcess::startDetached(u"systemctl"_s, {action});
}

void Apps::activate(const QString &id)
{
    if (id == u"start")
        return toggleStart();
    const auto open = windowsOf(id);
    if (open.isEmpty()) {
        if (const KService::Ptr service = KService::serviceByDesktopName(id))
            QProcess::startDetached(u"gio"_s, {u"launch"_s, service->entryPath()});
        return;
    }
    for (PlasmaWindow *w : open) {
        if (w->isActive()) {
            w->requestToggleMinimized();
            return;
        }
    }
    open.last()->requestActivate();
}
