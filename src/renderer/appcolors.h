// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Each app's color for its bead, sampled once from its icon and cached
// (core appcolor.h). Sampling loads the icon at 32 px and scans 1024
// pixels, once per app: cheap, so it runs on the GUI thread, where QIcon and
// QPixmap must live. Without a QGuiApplication (unit tests of the center)
// it samples nothing.

#pragma once

#include <QColor>
#include <QHash>
#include <QString>

class AppColors
{
public:
    /// The color for `app`: its icon's dominant color (an icon name, or an
    /// absolute file path), else the hue hashed from its key. The first
    /// answer for an app is kept.
    QColor colorFor(const QString &app, const QString &iconName);
    /// The icon's dominant color alone, or an invalid QColor.
    static QColor sample(const QString &iconName);
    /// The fallback: a hue made from the app's key (PLACEHOLDER look).
    static QColor hashed(const QString &app);

private:
    QHash<QString, QColor> m_cache;
};
