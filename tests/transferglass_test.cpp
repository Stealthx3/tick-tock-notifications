// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// TransferGlass.qml with the software renderer, where its shader cannot run:
// the water is flat and still, at the right height, for both directions. The
// moving water is in the end-to-end case `transfers`.

#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTest>

#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;

class TransferGlassTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void flatWithoutItsShader_data()
    {
        QTest::addColumn<bool>("upload");
        QTest::addColumn<double>("progress");
        QTest::addColumn<double>("level");
        QTest::newRow("download") << false << 0.25 << 0.25;
        QTest::newRow("upload") << true << 0.25 << 0.75;
        QTest::newRow("download at first") << false << 0.0 << 0.0;
        QTest::newRow("upload at first") << true << 0.0 << 1.0;
        QTest::newRow("download done") << false << 1.0 << 1.0;
        QTest::newRow("upload done") << true << 1.0 << 0.0;
        QTest::newRow("upload that says nothing") << true << -1.0 << 0.0;
    }
    void flatWithoutItsShader()
    {
        QFETCH(bool, upload);
        QFETCH(double, progress);
        QFETCH(double, level);
        QQuickView view;
        view.setColor(Qt::black);
        QQmlComponent c(view.engine());
        c.setData(R"(
            import QtQuick
            import org.ticktock.notifications
            Item {
                property alias glass: g
                width: 100; height: 100
                TransferGlass { id: g; anchors.fill: parent; color: "#3a6fd0"; active: true; time: 1000; flat: false; upload: false; progress: 0 }
            })",
                  QUrl(u"file:///glass.qml"_s));
        std::unique_ptr<QObject> root(c.create());
        QVERIFY2(root, qPrintable(c.errorString()));
        view.setContent(QUrl(), nullptr, root.get());
        view.resize(100, 100);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        auto *glass = root->property("glass").value<QObject *>();
        glass->setProperty("upload", upload);
        glass->setProperty("progress", progress);
        QCOMPARE(glass->property("level").toDouble(), level);
        QVERIFY(!glass->property("usable").toBool());
        QVERIFY(!glass->property("moving").toBool());
        const QImage shot = view.grabWindow();
        // Near the middle: water exactly below the level, and nothing above it.
        for (int y = 5; y < 96; y += 5) {
            if (std::abs(y - 100 * (1 - level)) < 2) {
                continue;
            }
            const QColor at = shot.pixelColor(62, y);
            QVERIFY2((at.blue() > 180 && at.red() < 100) == (y > 100 * (1 - level)), qPrintable(u"%1 %2"_s.arg(y).arg(at.name())));
            QVERIFY(y > 100 * (1 - level) || at == QColor(Qt::black));
        }
    }
};

QTEST_MAIN(TransferGlassTest)
#include "transferglass_test.moc"
