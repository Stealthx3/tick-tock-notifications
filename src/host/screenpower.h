// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Whether a screen is lit: KWin's power state of each output
// (org_kde_kwin_dpms, the protocol PowerDevil and kscreen-doctor turn the
// screens off with). With the screens off and no lock screen (power saving
// with locking turned off) KWin keeps the outputs and presents nothing on
// them, so a surface there cannot be seen, and a frame drawn for it can wait
// for the screen (docs/status/2026-12-25-screens-off-unlocked.md).
//
// Read on Qt's own Wayland connection and its default queue, so the events
// come on the main thread. Qt's wl_output of each screen is used as it is;
// nothing here binds an output. Where the compositor has no such protocol,
// or before KWin has said, every screen counts as lit.

#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>

struct wl_registry;
struct org_kde_kwin_dpms;
struct org_kde_kwin_dpms_manager;
class QScreen;

class ScreenPower : public QObject
{
    Q_OBJECT
public:
    explicit ScreenPower(QObject *parent = nullptr);
    ~ScreenPower() override;

    /// Whether KWin said this screen is off (standby, suspend or off).
    bool isDark(const QScreen *screen) const;
    /// "Virtual-0=on Virtual-1=off", for the log and the tests.
    QString describe() const;

Q_SIGNALS:
    void changed();

private:
    struct Output {
        QPointer<QScreen> screen;
        org_kde_kwin_dpms *dpms = nullptr;
        ScreenPower *owner = nullptr;
        quint32 pending = 0;
        quint32 mode = 0; ///< org_kde_kwin_dpms mode: 0 on, 1 standby, 2 suspend, 3 off
    };
    void watch(QScreen *screen);
    void forget(QScreen *screen);
    static void onGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version);
    static void onGlobalRemove(void *data, wl_registry *registry, uint32_t name);
    static void onSupported(void *data, org_kde_kwin_dpms *dpms, uint32_t supported);
    static void onMode(void *data, org_kde_kwin_dpms *dpms, uint32_t mode);
    static void onDone(void *data, org_kde_kwin_dpms *dpms);

    wl_registry *m_registry = nullptr;
    org_kde_kwin_dpms_manager *m_manager = nullptr;
    uint32_t m_managerName = 0;
    QHash<const QScreen *, Output *> m_outputs;
};
