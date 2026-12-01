// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The renderer samples a real icon file of a known color, once per app.

#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

#include "appcolors.h"

class AppColorsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void knownColorIcon()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // A teal disc on a transparent square, with a white mark on it.
        QImage image(64, 64, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        {
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0x1a, 0x9e, 0x8c));
            p.drawEllipse(2, 2, 60, 60);
            p.setBrush(Qt::white);
            p.drawRect(26, 14, 12, 36);
        }
        const QString path = dir.filePath(QStringLiteral("teal.png"));
        QVERIFY(image.save(path));

        const QColor c = AppColors::sample(path);
        QVERIFY(c.isValid());
        QVERIFY2(qAbs(c.red() - 0x1a) <= 8 && qAbs(c.green() - 0x9e) <= 8 && qAbs(c.blue() - 0x8c) <= 8, qPrintable(c.name()));

        // Cached per app: the first answer stays, even for another icon.
        AppColors colors;
        QCOMPARE(colors.colorFor(QStringLiteral("org.example.Teal"), path).name(), c.name());
        QCOMPARE(colors.colorFor(QStringLiteral("org.example.Teal"), QString()).name(), c.name());
        // No icon: the hue from the app's key.
        QCOMPARE(colors.colorFor(QStringLiteral("org.example.None"), QString()), AppColors::hashed(QStringLiteral("org.example.None")));
        // A missing file is no icon.
        QVERIFY(!AppColors::sample(dir.filePath(QStringLiteral("missing.png"))).isValid());
    }
};

QTEST_MAIN(AppColorsTest)
#include "appcolors_test.moc"
