// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// notifications-job-client: plays an app reporting a file transfer over
// org.kde.JobViewServer, as KIO does (end-to-end tests only). A job view
// lives as long as the connection that asked for it, so this stays running.
//
// Usage: notifications-job-client <desktop entry> <title> <percent>... [--hold MS]
//        [--from <source> --to <destination URL>] [--file <name>]
// Each percent is sent 300 ms apart; then it holds, and terminates the job.
// "pause" and "resume" among the percents suspend the job and go on with it.
// --from and --to are said as KIO's copy job says them, --file as KDE Connect
// does when it sends one.

#include <QCoreApplication>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QThread>

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    int hold = 1000;
    if (const int i = args.indexOf(u"--hold"_s); i >= 0 && i + 1 < args.size()) {
        hold = args[i + 1].toInt();
        args.remove(i, 2);
    }
    QVariantMap about;
    const auto take = [&args](const QString &option) {
        const int i = args.indexOf(option);
        if (i < 0 || i + 1 >= args.size()) {
            return QString();
        }
        const QString v = args[i + 1];
        args.remove(i, 2);
        return v;
    };
    if (const QString from = take(u"--from"_s); !from.isEmpty()) {
        about[u"descriptionLabel1"_s] = u"Quelle"_s; // translated: nothing may go by it
        about[u"descriptionValue1"_s] = from;
    }
    if (const QString to = take(u"--to"_s); !to.isEmpty()) {
        about[u"descriptionLabel2"_s] = u"Ziel"_s;
        about[u"descriptionValue2"_s] = to;
        about[u"destUrl"_s] = to;
    }
    if (const QString file = take(u"--file"_s); !file.isEmpty()) {
        about[u"descriptionLabel1"_s] = u"File"_s;
        about[u"descriptionValue1"_s] = file;
    }
    // --inhibit: an app asking for quiet (a call, a presentation) for the
    // --hold time; the inhibition lasts while this process is on the bus.
    if (args.value(0) == u"--inhibit"_s) {
        QDBusInterface notifications(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s, u"org.freedesktop.Notifications"_s);
        QDBusReply<uint> cookie = notifications.call(u"Inhibit"_s, u"org.ticktock.Test"_s, u"e2e"_s, QVariantMap());
        if (!cookie.isValid()) {
            qCritical("Inhibit failed: %s", qPrintable(cookie.error().message()));
            return 1;
        }
        QThread::msleep(hold);
        notifications.call(u"UnInhibit"_s, cookie.value());
        return 0;
    }
    // --lock: the lock screen comes, and goes after the --hold time.
    if (args.value(0) == u"--lock"_s) {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerService(u"org.freedesktop.ScreenSaver"_s)) {
            qCritical("another lock screen is here");
            return 1;
        }
        QThread::msleep(300); // its name reaches whoever listens
        for (const bool locked : {true, false}) {
            auto changed = QDBusMessage::createSignal(u"/ScreenSaver"_s, u"org.freedesktop.ScreenSaver"_s, u"ActiveChanged"_s);
            changed << locked;
            bus.send(changed);
            QThread::msleep(locked ? hold : 300);
        }
        return 0;
    }
    // --own NAME: another program holding a bus name (another notification
    // server, say) for the --hold time, then letting it go.
    if (args.value(0) == u"--own"_s && args.size() > 1) {
        if (!QDBusConnection::sessionBus().registerService(args[1])) {
            qCritical("%s is taken", qPrintable(args[1]));
            return 1;
        }
        QThread::msleep(hold);
        return 0;
    }
    if (args.size() < 3) {
        qCritical("usage: notifications-job-client <desktop entry> <title> <percent>... [--hold MS] | --inhibit [--hold MS] | --lock [--hold MS] | --own NAME [--hold MS]");
        return 2;
    }
    QDBusInterface server(u"org.kde.JobViewServer"_s, u"/JobViewServer"_s, u"org.kde.JobViewServerV2"_s);
    QVariantMap hints = about;
    hints[u"title"_s] = args[1];
    QDBusReply<QDBusObjectPath> path = server.call(u"requestView"_s, args[0], 3, hints);
    if (!path.isValid()) {
        qCritical("requestView failed: %s", qPrintable(path.error().message()));
        return 1;
    }
    QDBusInterface job(u"org.kde.JobViewServer"_s, path.value().path(), u"org.kde.JobViewV3"_s);
    for (int i = 2; i < args.size(); ++i) {
        QVariantMap now{{u"title"_s, args[1]}};
        if (args[i] == u"pause"_s || args[i] == u"resume"_s) {
            now[u"suspended"_s] = args[i] == u"pause"_s;
        } else {
            now[u"percent"_s] = args[i].toUInt();
        }
        job.call(u"update"_s, now);
        QThread::msleep(300);
    }
    QThread::msleep(hold);
    job.call(u"terminate"_s, 0u, QString(), QVariantMap());
    QThread::msleep(300);
    return 0;
}
