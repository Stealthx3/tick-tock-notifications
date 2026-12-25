// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// RecallButton.qml's states by each input: aimed, pressed, let go, slid off,
// and the turn between off and on (maintainer, 2026-12-16). Offscreen; it
// needs org.ticktock.themes (QML_IMPORT_PATH).
//
// Built twice. With MOUSE_AS_TOUCHPAD the mouse is Qt's Wayland platform's
// in a real session: that platform registers a touchpad device (pointer type
// Finger) for a seat with a pointer where the compositor has pointer
// gestures, as KWin has. When the pointer is there as the app starts, Qt
// makes no other mouse device, and every mouse event comes with that one.

#include <QGuiApplication>
#include <QPointingDevice>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <cmath>

#ifdef HAVE_GUI_PRIVATE
#include <qpa/qwindowsysteminterface.h>
#include <qpa/qwindowsysteminterface_p.h>
#endif

using namespace Qt::StringLiterals;

class RecallButtonTest : public QObject
{
    Q_OBJECT

    QQuickView m_view;
    QQuickItem *m_button = nullptr;
    const QPoint m_on{100, 40}, m_off{100, 110}, m_edge{31, 40};

    bool is(const char *property) const { return m_button->property(property).toBool(); }
    double at(const char *property) const { return m_button->property(property).toDouble(); }
#ifdef HAVE_GUI_PRIVATE
    void penAt(QPoint p, Qt::MouseButtons buttons)
    {
        static const QPointingDevice *stylus = [] {
            auto *d = new QPointingDevice(u"pen"_s, 77, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                          QInputDevice::Capability::Position | QInputDevice::Capability::Pressure | QInputDevice::Capability::Hover, 1, 3);
            QWindowSystemInterface::registerInputDevice(d);
            // As Qt's Wayland platform: Qt makes the mouse events a pen's
            // unhandled ones turn into, not the platform.
            QWindowSystemInterfacePrivate::TabletEvent::setPlatformSynthesizesMouse(false);
            return d;
        }();
        QWindowSystemInterface::handleTabletEvent(&m_view, stylus, p, m_view.mapToGlobal(p), buttons, buttons ? 0.5 : 0, 0, 0, 0, 0, 0, Qt::NoModifier);
        QCoreApplication::processEvents();
    }
#endif

private Q_SLOTS:
    void init()
    {
        m_view.engine()->clearComponentCache();
        m_view.setResizeMode(QQuickView::SizeRootObjectToView);
        m_view.resize(240, 140);
        QQmlComponent c(m_view.engine());
        c.setData(R"(
            import QtQuick
            import org.ticktock.notifications
            Item {
                focus: true
                RecallButton { objectName: "b"; x: 30; y: 20; width: 160; height: 40; label: "Do not disturb"; checkable: true }
            })",
                  QUrl(u"qrc:/test.qml"_s));
        QObject *root = c.create();
        QVERIFY2(root, qPrintable(c.errorString()));
        m_view.setContent(QUrl(), nullptr, root);
        m_view.show();
        m_view.requestActivate();
        QVERIFY(QTest::qWaitForWindowExposed(&m_view));
        m_button = root->findChild<QQuickItem *>(u"b"_s);
        QVERIFY(m_button);
        QTest::mouseMove(&m_view, m_off);
        QTRY_VERIFY(!is("aimed"));
    }

    void mouse()
    {
        QSignalSpy activated(m_button, SIGNAL(activated()));
        QTest::mouseMove(&m_view, m_on);
        QTRY_VERIFY(is("aimed"));
        QTRY_COMPARE(at("aim"), 1.0); // filled, over aimFill
        QVERIFY(!is("pressed"));
        QTest::mousePress(&m_view, Qt::LeftButton, {}, m_on);
        QVERIFY(is("pressed")); // at once
        QTRY_COMPARE(at("press"), 1.0);
        QCOMPARE(activated.count(), 0); // not before it is let go
        QTest::mouseRelease(&m_view, Qt::LeftButton, {}, m_on);
        QCOMPARE(activated.count(), 1);
        QVERIFY(!is("pressed"));
        QTRY_COMPARE(at("press"), 0.0);
        QVERIFY(is("aimed")); // still under the pointer after it is let go
        QTest::mouseMove(&m_view, m_off);
        QTRY_COMPARE(at("aim"), 0.0);
    }

    void aQuickTapStillShows()
    {
        QTest::mouseMove(&m_view, m_on);
        QTest::mouseClick(&m_view, Qt::LeftButton, {}, m_on);
        QTRY_COMPARE(at("press"), 1.0); // though it is let go already
        QTRY_COMPARE(at("press"), 0.0);
    }

    void slidingOffCancels()
    {
        QSignalSpy activated(m_button, SIGNAL(activated()));
        QTest::mouseMove(&m_view, m_on);
        QTest::mousePress(&m_view, Qt::LeftButton, {}, m_on);
        QVERIFY(is("pressed"));
        QTest::mouseMove(&m_view, m_off);
        QTRY_VERIFY(!is("pressed"));
        QTRY_VERIFY(!is("aimed")); // nor aimed, though Qt Quick tells no hover meanwhile
        QTest::mouseRelease(&m_view, Qt::LeftButton, {}, m_off);
        QCOMPARE(activated.count(), 0);
        QTest::qWait(100);
        QVERIFY(!is("aimed")); // not lit again as it is let go
        // And back on before letting go: pressed again, and it counts.
        QTest::mouseMove(&m_view, m_on);
        QTest::mousePress(&m_view, Qt::LeftButton, {}, m_on);
        QTest::mouseMove(&m_view, m_off);
        QTest::mouseMove(&m_view, m_on);
        QTRY_VERIFY(is("pressed"));
        QVERIFY(is("aimed"));
        QTest::mouseRelease(&m_view, Qt::LeftButton, {}, m_on);
        QCOMPARE(activated.count(), 1);
    }

    void theDipDoesNotSlipOffAtTheEdge()
    {
        // A press at its very edge stays on it while the drawing shrinks.
        QSignalSpy activated(m_button, SIGNAL(activated()));
        QTest::mouseMove(&m_view, m_edge);
        QTest::mousePress(&m_view, Qt::LeftButton, {}, m_edge);
        QTRY_COMPARE(at("press"), 1.0);
        QVERIFY(is("pressed"));
        QTest::mouseRelease(&m_view, Qt::LeftButton, {}, m_edge);
        QCOMPARE(activated.count(), 1);
    }

    void touch()
    {
        QSignalSpy activated(m_button, SIGNAL(activated()));
        auto *screen = QTest::createTouchDevice();
        QTest::touchEvent(&m_view, screen).press(0, m_on, &m_view);
        QVERIFY(is("pressed")); // at once: a finger has no hover
        QVERIFY(!is("aimed"));
        QTest::touchEvent(&m_view, screen).release(0, m_on, &m_view);
        QCOMPARE(activated.count(), 1);
        QVERIFY(!is("aimed")); // nothing is left lit where the finger was
        QTest::touchEvent(&m_view, screen).press(0, m_on, &m_view);
        QTest::touchEvent(&m_view, screen).move(0, m_off, &m_view);
        QTRY_VERIFY(!is("pressed")); // Qt gives a finger's moves with the next frame
        QTest::touchEvent(&m_view, screen).release(0, m_off, &m_view);
        QCOMPARE(activated.count(), 1); // slid off
    }

    void pen()
    {
#ifdef HAVE_GUI_PRIVATE
        QSignalSpy activated(m_button, SIGNAL(activated()));
        penAt(m_off, Qt::NoButton);
        penAt(m_on, Qt::NoButton);
        QTRY_VERIFY(is("aimed")); // held over it
        penAt(m_on, Qt::LeftButton);
        QVERIFY(is("pressed"));
        penAt(m_on, Qt::NoButton);
        QCOMPARE(activated.count(), 1);
        penAt(m_on, Qt::LeftButton);
        penAt(m_off, Qt::LeftButton);
        penAt(m_off, Qt::NoButton);
        QCOMPARE(activated.count(), 1); // slid off
#else
        QSKIP("needs Qt's private Gui headers");
#endif
    }

    void keys_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("Return") << int(Qt::Key_Return);
        QTest::newRow("Enter") << int(Qt::Key_Enter);
        QTest::newRow("Space") << int(Qt::Key_Space);
    }
    void keys()
    {
        QFETCH(int, key);
        QSignalSpy activated(m_button, SIGNAL(activated()));
        m_button->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(is("aimed")); // the keyboard on it is its aim
        QTest::keyPress(&m_view, Qt::Key(key));
        QVERIFY(is("pressed"));
        QCOMPARE(activated.count(), 0);
        QTest::keyRelease(&m_view, Qt::Key(key));
        QCOMPARE(activated.count(), 1);
        QVERIFY(!is("pressed"));
        // Focus gone while it is held: it does nothing.
        QTest::keyPress(&m_view, Qt::Key(key));
        m_button->setFocus(false);
        QVERIFY(!is("pressed"));
        QTest::keyRelease(&m_view, Qt::Key(key));
        QCOMPARE(activated.count(), 1);
    }

    void turnsOverWhoeverChangesIt()
    {
        QVERIFY(!is("shownOn"));
        m_button->setProperty("on", true);
        QVERIFY(!is("shownOn")); // the old side until it is edge on
        QTRY_VERIFY(at("turn") > 0);
        QTRY_VERIFY(is("shownOn"));
        QTRY_COMPARE(at("turn"), 0.0);
        m_button->setProperty("on", false);
        QTRY_VERIFY(!is("shownOn"));
    }

    void onIsNotAimed()
    {
        // On and left alone, and off and aimed, are different fills.
        auto *face = m_button->findChild<QQuickItem *>(u"b-face"_s);
        QVERIFY(face);
        QTest::mouseMove(&m_view, m_on);
        QTRY_COMPARE(at("aim"), 1.0);
        const QColor aimed = face->property("color").value<QColor>();
        QTest::mouseMove(&m_view, m_off);
        QTRY_COMPARE(at("aim"), 0.0);
        const QColor rest = face->property("color").value<QColor>();
        m_button->setProperty("on", true);
        QTRY_VERIFY(is("shownOn"));
        const QColor on = face->property("color").value<QColor>();
        const auto apart = [](const QColor &a, const QColor &b) {
            return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue());
        };
        qInfo() << "rest" << rest.name() << "aimed" << aimed.name() << "on" << on.name();
        QVERIFY(apart(rest, aimed) > 60);
        QVERIFY(apart(on, aimed) > 150);
    }

    void theLabelReadsThroughout()
    {
        // At rest, aimed, through the press, held, and on: the worst moment
        // lasts a frame or two, on the way between the two labels.
        auto *face = m_button->findChild<QQuickItem *>(u"b-face"_s);
        auto *label = m_button->findChild<QQuickItem *>(u"b-label"_s);
        QVERIFY(face && label);
        const auto contrast = [&] {
            const auto light = [](const QColor &c) {
                const auto part = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
                return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF()) + 0.05;
            };
            const double a = light(face->property("color").value<QColor>()), b = light(label->property("color").value<QColor>());
            return std::max(a, b) / std::min(a, b);
        };
        QVERIFY(contrast() > 7);
        QTest::mouseMove(&m_view, m_on);
        QTRY_COMPARE(at("aim"), 1.0);
        QVERIFY(contrast() > 4.5);
        QTest::mousePress(&m_view, Qt::LeftButton, {}, m_on);
        double least = 21;
        while (at("press") < 1.0) {
            QTest::qWait(1);
            least = std::min(least, contrast());
        }
        qInfo() << "least on the way" << least << "pressed" << contrast();
        QVERIFY(least > 3.5);
        QVERIFY(contrast() > 7);
        QTest::mouseRelease(&m_view, Qt::LeftButton, {}, m_on);
        m_button->setProperty("on", true);
        QTRY_VERIFY(is("shownOn"));
        QTRY_COMPARE(at("turn"), 0.0);
        QTRY_COMPARE(at("press"), 0.0);
        QVERIFY(contrast() > 7);
    }

    void dimmedTakesNothing()
    {
        QSignalSpy activated(m_button, SIGNAL(activated()));
        m_button->setProperty("dimmed", true);
        QTest::mouseMove(&m_view, m_on);
        QTest::mouseClick(&m_view, Qt::LeftButton, {}, m_on);
        QVERIFY(!is("aimed"));
        QCOMPARE(activated.count(), 0);
    }

    void reducedMotionChangesColorsOnly()
    {
        m_button->setProperty("motionScale", 0);
        auto *face = m_button->findChild<QQuickItem *>(u"b-face"_s);
        QTest::mouseMove(&m_view, m_on);
        QTRY_VERIFY(is("aimed"));
        QCOMPARE(at("aim"), 1.0); // at once
        QCOMPARE(face->property("grow").toDouble(), 0.0);
        QTest::mouseClick(&m_view, Qt::LeftButton, {}, m_on);
        QCOMPARE(at("press"), 1.0); // the flash still shows, then goes
        QCOMPARE(face->property("grow").toDouble(), 0.0);
        QTRY_COMPARE(at("press"), 0.0);
        m_button->setProperty("on", true);
        QVERIFY(is("shownOn")); // no turn
        QCOMPARE(at("turn"), 0.0);
    }
};

#ifdef MOUSE_AS_TOUCHPAD
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    // Before any mouse is made, as the platform does it as it connects.
    auto *pad = new QPointingDevice(u"touchpad"_s, 0, QInputDevice::DeviceType::TouchPad, QPointingDevice::PointerType::Finger,
                                    QInputDevice::Capability::Position, 1, 0, QString(), QPointingDeviceUniqueId(), &app);
    QWindowSystemInterface::registerInputDevice(pad);
    if (QPointingDevice::primaryPointingDevice() != pad) {
        qCritical("the touchpad device is not the mouse's here: nothing to test");
        return 1;
    }
    RecallButtonTest test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}
#else
QTEST_MAIN(RecallButtonTest)
#endif
#include "recallbutton_test.moc"
