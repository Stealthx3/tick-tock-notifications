// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "appcolors.h"

#include <QGuiApplication>
#include <QIcon>
#include <QImage>

#include <appcolor.h>

QColor AppColors::colorFor(const QString &app, const QString &iconName)
{
    const auto it = m_cache.constFind(app);
    if (it != m_cache.constEnd()) {
        return *it;
    }
    QColor c = sample(iconName);
    if (!c.isValid()) {
        c = hashed(app);
    }
    m_cache.insert(app, c);
    return c;
}

QColor AppColors::sample(const QString &iconName)
{
    if (iconName.isEmpty() || !qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        return {};
    }
    const QIcon icon = iconName.startsWith(u'/') ? QIcon(iconName) : QIcon::fromTheme(iconName);
    if (icon.isNull()) {
        return {};
    }
    const QImage image = icon.pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
    if (image.isNull()) {
        return {};
    }
    // ARGB32 rows are 0xAARRGGBB words; scan row by row (rows may be padded).
    QList<quint32> pixels;
    pixels.reserve(image.width() * image.height());
    for (int y = 0; y < image.height(); ++y) {
        const auto *row = reinterpret_cast<const quint32 *>(image.constScanLine(y));
        pixels.append(QList<quint32>(row, row + image.width()));
    }
    const auto rgb = ticktock::notifications::dominantColor(pixels.constData(), size_t(pixels.size()));
    return rgb ? QColor(rgb->r, rgb->g, rgb->b) : QColor();
}

QColor AppColors::hashed(const QString &app)
{
    return QColor::fromHsv(int(qHash(app) % 360), 120, 185);
}
