// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The app's color from its icon's pixels (core appcolor.h).

#include <QTest>

#include <vector>

#include <appcolor.h>

using namespace ticktock::notifications;

class AppColorTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void dominantWins()
    {
        // 60 red, 30 blue, 10 transparent green, 40 white: red wins.
        std::vector<std::uint32_t> px;
        px.insert(px.end(), 60, 0xffe01010u);
        px.insert(px.end(), 30, 0xff1030e0u);
        px.insert(px.end(), 10, 0x0010e010u);
        px.insert(px.end(), 40, 0xffffffffu);
        const auto c = dominantColor(px.data(), px.size());
        QVERIFY(c.has_value());
        QCOMPARE(int(c->r), 0xe0);
        QCOMPARE(int(c->g), 0x10);
        QCOMPARE(int(c->b), 0x10);
    }

    void neutralOrEmptyFallsBack()
    {
        // Greys, black and white only: a symbolic icon keeps the fallback.
        std::vector<std::uint32_t> px;
        px.insert(px.end(), 50, 0xff808080u);
        px.insert(px.end(), 50, 0xff101010u);
        px.insert(px.end(), 50, 0xffffffffu);
        QVERIFY(!dominantColor(px.data(), px.size()).has_value());
        QVERIFY(!dominantColor(nullptr, 0).has_value());
        // Fully transparent.
        std::vector<std::uint32_t> clear(64, 0x00ff0000u);
        QVERIFY(!dominantColor(clear.data(), clear.size()).has_value());
        // A speck of color (under 5 %) in a grey icon: still the fallback.
        px.insert(px.end(), 3, 0xffe01010u);
        QVERIFY(!dominantColor(px.data(), px.size()).has_value());
    }
};

QTEST_GUILESS_MAIN(AppColorTest)
#include "appcolor_test.moc"
