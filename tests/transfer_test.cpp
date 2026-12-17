// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Which way a file job goes (transfer.h), by what each program reports
// (docs/transfers.md).

#include <transfer.h>

#include <QTest>

using namespace ticktock::notifications;
using namespace Qt::StringLiterals;

class TransferTest : public QObject
{
    Q_OBJECT

    const std::vector<Mount> m_mounts = parseMountInfo(
        "22 1 8:2 / / rw,relatime shared:1 - ext4 /dev/sda2 rw\n"
        "30 22 0:26 / /run/user/1000/kio-fuse-AbCdEf rw - fuse.kio-fuse kio-fuse rw\n"
        "31 22 0:27 / /mnt/My\\040Share rw shared:5 master:2 - cifs //server/share rw\n"
        "32 22 0:28 / /data/me/Vaults/Work rw - fuse.gocryptfs /data/me/.work rw\n"
        "33 22 8:17 / /media/stick rw - vfat /dev/sdb1 rw\n"
        "broken line\n");

private Q_SLOTS:
    void mounts()
    {
        QCOMPARE(m_mounts.size(), std::size_t(5));
        QCOMPARE(m_mounts[2].point, std::string("/mnt/My Share"));
        QCOMPARE(m_mounts[2].type, std::string("cifs"));
    }
    void places_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<int>("place");
        const int here = int(Place::Here), away = int(Place::Away), unknown = int(Place::Unknown);
        QTest::newRow("path") << u"/data/me/a.iso"_s << here;
        QTest::newRow("file url") << u"file:///data/me/a%20b.iso"_s << here;
        QTest::newRow("sftp") << u"sftp://server/data/a.iso"_s << away;
        QTest::newRow("upper case") << u"SMB://server/share"_s << away;
        QTest::newRow("phone") << u"mtp:/Pixel/Internal storage"_s << away;
        QTest::newRow("kde connect folder") << u"kdeconnect://abc/storage"_s << away;
        QTest::newRow("trash") << u"trash:/"_s << here;
        QTest::newRow("share mounted") << u"/mnt/My Share/a.iso"_s << away;
        QTest::newRow("share mounted, url") << u"file:///mnt/My%20Share/a.iso"_s << away;
        QTest::newRow("beside the share") << u"/mnt/My Shared/a.iso"_s << here;
        QTest::newRow("kio's own mount") << u"/run/user/1000/kio-fuse-AbCdEf/sftp/server/a"_s << away;
        QTest::newRow("a vault is here") << u"/data/me/Vaults/Work/a"_s << here;
        QTest::newRow("a stick is here") << u"/media/stick/a"_s << here;
        QTest::newRow("nothing") << QString() << unknown;
        QTest::newRow("a device's name") << u"Pixel 12"_s << unknown;
        QTest::newRow("a name with a colon") << u"Note: draft.txt"_s << unknown;
        QTest::newRow("another scheme") << u"whatever://x/y"_s << unknown;
    }
    void places()
    {
        QFETCH(QString, url);
        QFETCH(int, place);
        QCOMPARE(int(placeOf(url.toStdString(), m_mounts)), place);
    }
    void directions()
    {
        const auto way = [this](const char *app, const char *from, const char *to, bool oneField = false) {
            const std::optional<bool> up = isUpload({app, placeOf(from, m_mounts), placeOf(to, m_mounts), oneField});
            return up ? (*up ? u"up"_s : u"down"_s) : u"untold"_s;
        };
        QCOMPARE(way("org.kde.dolphin", "/data/me/a", "sftp://server/b"), u"up"_s);
        QCOMPARE(way("org.kde.dolphin", "/data/me/a", "/mnt/My Share/a"), u"up"_s);
        QCOMPARE(way("org.kde.dolphin", "sftp://server/b", "/data/me"), u"down"_s);
        QCOMPARE(way("org.kde.dolphin", "/data/me/a", "/media/stick"), u"down"_s);
        QCOMPARE(way("org.kde.dolphin", "sftp://one/a", "smb://two/b"), u"down"_s);
        // The browser extension: an address, and a folder here.
        QCOMPARE(way("firefox", "https://example.org/a.iso", "/data/me/Downloads"), u"down"_s);
        // Not told yet, or never.
        QCOMPARE(way("org.kde.dolphin", "", "sftp://server/b"), u"untold"_s);
        QCOMPARE(way("org.kde.ark", "", ""), u"untold"_s);
        QCOMPARE(way("org.kde.ark", "a.txt", "", true), u"untold"_s);
        // KDE Connect: a file to the phone, and one from it.
        QCOMPARE(way("org.kde.kdeconnect.daemon", "photo.jpg", "", true), u"up"_s);
        QCOMPARE(way("org.kde.kdeconnect.daemon", "Pixel 12", "/data/me/Downloads"), u"down"_s);
        QCOMPARE(way("org.kde.kdeconnect.daemon", "", ""), u"untold"_s);
    }
};

QTEST_GUILESS_MAIN(TransferTest)
#include "transfer_test.moc"
