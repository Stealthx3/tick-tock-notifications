// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "screenpower.h"

#include "wayland-dpms-client-protocol.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QScreen>

#include <cstring>

Q_LOGGING_CATEGORY(lcPower, "org.ticktock.notifications.screens", QtInfoMsg)

namespace
{
wl_display *qtDisplay()
{
    auto *app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    return app ? app->display() : nullptr;
}
wl_output *qtOutput(QScreen *screen)
{
    auto *native = screen ? screen->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
    return native ? native->output() : nullptr;
}
}

ScreenPower::ScreenPower(QObject *parent)
    : QObject(parent)
{
    wl_display *display = qtDisplay();
    if (!display) {
        return; // not on Wayland (tests offscreen): every screen is lit
    }
    static const wl_registry_listener listener = {
        .global = &ScreenPower::onGlobal,
        .global_remove = &ScreenPower::onGlobalRemove,
    };
    // Qt's display and default queue: the events are dispatched on the main
    // thread, with Qt's own.
    m_registry = wl_display_get_registry(display);
    wl_registry_add_listener(m_registry, &listener, this);
    wl_display_flush(display);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &ScreenPower::watch);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
        forget(screen);
        Q_EMIT changed();
    });
}

ScreenPower::~ScreenPower()
{
    for (const QScreen *s : m_outputs.keys()) {
        forget(const_cast<QScreen *>(s));
    }
    if (m_manager) {
        org_kde_kwin_dpms_manager_destroy(m_manager);
    }
    if (m_registry) {
        wl_registry_destroy(m_registry);
    }
}

bool ScreenPower::isDark(const QScreen *screen) const
{
    const Output *o = m_outputs.value(screen);
    return o && o->mode != ORG_KDE_KWIN_DPMS_MODE_ON;
}

QString ScreenPower::describe() const
{
    QStringList out;
    for (QScreen *s : QGuiApplication::screens()) {
        const Output *o = m_outputs.value(s);
        out << s->name() + u'=' + (!o ? QStringLiteral("unknown") : isDark(s) ? QStringLiteral("off") : QStringLiteral("on"));
    }
    return out.join(u' ');
}

void ScreenPower::watch(QScreen *screen)
{
    if (!m_manager || m_outputs.contains(screen)) {
        return;
    }
    wl_output *output = qtOutput(screen);
    if (!output) {
        return;
    }
    static const org_kde_kwin_dpms_listener listener = {
        .supported = &ScreenPower::onSupported,
        .mode = &ScreenPower::onMode,
        .done = &ScreenPower::onDone,
    };
    auto *o = new Output;
    o->screen = screen;
    o->owner = this;
    o->dpms = org_kde_kwin_dpms_manager_get(m_manager, output);
    org_kde_kwin_dpms_add_listener(o->dpms, &listener, o);
    m_outputs.insert(screen, o);
}

void ScreenPower::forget(QScreen *screen)
{
    if (Output *o = m_outputs.take(screen)) {
        org_kde_kwin_dpms_release(o->dpms);
        delete o;
    }
}

void ScreenPower::onGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    auto *self = static_cast<ScreenPower *>(data);
    if (std::strcmp(interface, org_kde_kwin_dpms_manager_interface.name) != 0 || self->m_manager) {
        return;
    }
    Q_UNUSED(version)
    self->m_manager = static_cast<org_kde_kwin_dpms_manager *>(wl_registry_bind(registry, name, &org_kde_kwin_dpms_manager_interface, 1));
    self->m_managerName = name;
    for (QScreen *s : QGuiApplication::screens()) {
        self->watch(s);
    }
}

void ScreenPower::onGlobalRemove(void *data, wl_registry *, uint32_t name)
{
    auto *self = static_cast<ScreenPower *>(data);
    if (!self->m_manager || name != self->m_managerName) {
        return;
    }
    for (const QScreen *s : self->m_outputs.keys()) {
        self->forget(const_cast<QScreen *>(s));
    }
    org_kde_kwin_dpms_manager_destroy(self->m_manager);
    self->m_manager = nullptr;
    Q_EMIT self->changed();
}

// KWin's virtual outputs say they do not support it, and still turn off
// with the others: what counts is the mode KWin reports.
void ScreenPower::onSupported(void *, org_kde_kwin_dpms *, uint32_t)
{
}

void ScreenPower::onMode(void *data, org_kde_kwin_dpms *, uint32_t mode)
{
    static_cast<Output *>(data)->pending = mode;
}

void ScreenPower::onDone(void *data, org_kde_kwin_dpms *)
{
    auto *o = static_cast<Output *>(data);
    if (o->mode == o->pending) {
        return;
    }
    o->mode = o->pending;
    ScreenPower *self = o->owner;
    qCInfo(lcPower) << "screens:" << self->describe();
    Q_EMIT self->changed();
}
