// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// notifications-test-window <title> [--fullscreen]: a plain maximized, or
// full-screen, window (end-to-end tests only). Over The Timepiece's edge it leaves no room, so The Timepiece
// folds to its bead (artbook rule 4.18), as on a desktop with a maximized
// app. It stays until terminated.

#include <QGuiApplication>
#include <QPainter>
#include <QRasterWindow>

class Plain : public QRasterWindow
{
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), QColor(0x30, 0x40, 0x50));
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    Plain w;
    w.setTitle(app.arguments().value(1, QStringLiteral("Test window")));
    w.resize(640, 400);
    if (app.arguments().contains(QStringLiteral("--fullscreen"))) {
        w.showFullScreen();
    } else {
        w.showMaximized();
    }
    return app.exec();
}
