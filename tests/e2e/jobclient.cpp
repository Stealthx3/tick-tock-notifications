// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// notifications-job-client: plays an app reporting a file transfer over
// org.kde.JobViewServer, as KIO does (end-to-end tests only). A job view
// lives as long as the connection that asked for it, so this stays running.
//
// Usage: notifications-job-client <desktop entry> <title> <percent>... [--hold MS]
// Each percent is sent 300 ms apart; then it holds, and terminates the job.

#include <QCoreApplication>
#include <QDBusInterface>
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
    if (args.size() < 3) {
        qCritical("usage: notifications-job-client <desktop entry> <title> <percent>... [--hold MS]");
        return 2;
    }
    QDBusInterface server(u"org.kde.JobViewServer"_s, u"/JobViewServer"_s, u"org.kde.JobViewServerV2"_s);
    const QVariantMap hints{{u"title"_s, args[1]}};
    QDBusReply<QDBusObjectPath> path = server.call(u"requestView"_s, args[0], 3, hints);
    if (!path.isValid()) {
        qCritical("requestView failed: %s", qPrintable(path.error().message()));
        return 1;
    }
    QDBusInterface job(u"org.kde.JobViewServer"_s, path.value().path(), u"org.kde.JobViewV3"_s);
    for (int i = 2; i < args.size(); ++i) {
        job.call(u"update"_s, QVariantMap{{u"percent"_s, args[i].toUInt()}, {u"title"_s, args[1]}});
        QThread::msleep(300);
    }
    QThread::msleep(hold);
    job.call(u"terminate"_s, 0u, QString(), QVariantMap());
    QThread::msleep(300);
    return 0;
}
