// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The notification pie (rule 6.5) and the history pie (rule 6.7) as menu
// documents. Qt's JSON reader checks the documents are well formed.

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <menus.h>

using namespace ticktock::notifications;
using namespace Qt::StringLiterals;

class MenusTest : public QObject
{
    Q_OBJECT

    static QJsonObject parse(const std::string &s)
    {
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(s), &err);
        if (err.error != QJsonParseError::NoError) {
            qWarning() << err.errorString() << QString::fromStdString(s);
        }
        return doc.object();
    }
    static QStringList ids(const QJsonArray &items)
    {
        QStringList out;
        for (const auto &v : items) {
            out << v.toObject().value(u"id").toString();
        }
        return out;
    }

private Q_SLOTS:
    // Dismiss is destructive: pulled past the rim, never run by a click.
    void dismissIsAPull()
    {
        NotificationMenuInput in;
        in.id = 4;
        const QJsonObject doc = QJsonDocument::fromJson(QByteArray::fromStdString(notificationMenu(in))).object();
        QCOMPARE(doc.value(QLatin1String("version")).toInt(), 2);
        const QJsonArray items = doc.value(QLatin1String("menu")).toObject().value(QLatin1String("items")).toArray();
        for (const QJsonValue &v : items) {
            const QJsonObject o = v.toObject();
            const bool dismiss = o.value(QLatin1String("id")).toString() == QLatin1String("dismiss");
            QCOMPARE(o.value(QLatin1String("control")).toObject().value(QLatin1String("type")).toString(), dismiss ? QStringLiteral("pull") : QString());
        }
    }

    void theLayoutArrangesTheSlices()
    {
        NotificationMenuInput in;
        in.id = 1;
        const auto ids = [](const std::string &json) {
            QStringList out;
            const QJsonObject menu = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object().value(QLatin1String("menu")).toObject();
            const QJsonArray items = menu.value(QLatin1String("items")).toArray();
            for (const QJsonValue &v : items) {
                out << v.toObject().value(QLatin1String("id")).toString();
            }
            return out.join(QLatin1Char(' '));
        };
        const QString all = QStringLiteral("copy settings actions open reply snooze mute dismiss");
        QCOMPARE(ids(notificationMenu(in)), all);
        // Reordered, with a gap; unknown and repeated entries keep their
        // places as gaps.
        in.layout = {"item:dismiss", "empty", "item:copy", "item:nonsense", "item:copy", "app:org.kde.dolphin"};
        QCOMPARE(ids(notificationMenu(in)), QStringLiteral("dismiss gap-1 copy gap-2 gap-3 gap-4"));
        // Without the fixed Dismiss, or with no slice: the default.
        in.layout = {"item:copy", "item:open"};
        QCOMPARE(ids(notificationMenu(in)), all);
        in.layout = {"empty"};
        QCOMPARE(ids(notificationMenu(in)), all);
    }

    // The installed descriptor offers exactly the pie's slices, in its default order.
    void theDescriptorMatchesThePie()
    {
        QFile f(QStringLiteral(PIE_DESCRIPTOR));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject d = QJsonDocument::fromJson(f.readAll()).object();
        NotificationMenuInput in;
        const QJsonObject menu = QJsonDocument::fromJson(QByteArray::fromStdString(notificationMenu(in))).object().value(QLatin1String("menu")).toObject();
        QStringList built, offered, layout, builtIcons, offeredIcons;
        for (const QJsonValue &v : menu.value(QLatin1String("items")).toArray()) {
            built << v.toObject().value(QLatin1String("id")).toString();
            builtIcons << v.toObject().value(QLatin1String("icon")).toString();
        }
        for (const QJsonValue &v : d.value(QLatin1String("items")).toArray()) {
            offered << v.toObject().value(QLatin1String("id")).toString();
            offeredIcons << v.toObject().value(QLatin1String("icon")).toString();
        }
        // Every slice draws the icon set's glyph (artbook edition 5.17, pp. 18
        // and 19): App actions and Snooze too, the same in the pie and in the
        // descriptor the editor shows.
        QCOMPARE(offeredIcons, builtIcons);
        for (const QString &icon : std::as_const(builtIcons)) {
            QVERIFY2(icon.startsWith(QLatin1String("tt-")), qPrintable(icon));
        }
        for (const QJsonValue &v : d.value(QLatin1String("layout")).toArray()) {
            layout << v.toString().mid(5);
        }
        QCOMPARE(d.value(QLatin1String("id")).toString(), QStringLiteral("notification"));
        QCOMPARE(offered, built);
        QCOMPARE(layout, built);
    }

    void oneLayoutForEveryApp()
    {
        NotificationMenuInput in;
        in.id = 42;
        in.sender = "Ann \"from work\"";
        in.app = "Chat";
        in.actions = {{"yes", "Yes"}, {"no", "No"}};
        in.hasReply = true;
        in.replyLabel = "Reply";
        const QJsonObject doc = parse(notificationMenu(in));
        QCOMPARE(doc.value(u"format").toString(), u"org.ticktock.menu"_s);
        QCOMPARE(doc.value(u"version").toInt(), 2);
        const QJsonObject menu = doc.value(u"menu").toObject();
        QCOMPARE(menu.value(u"label").toString(), u"Ann \"from work\""_s); // the hub names the sender
        const QJsonArray items = menu.value(u"items").toArray();
        // Left to right (rule 6.5): Open and Reply on top, Dismiss at the far end.
        QCOMPARE(ids(items), (QStringList{u"copy"_s, u"settings"_s, u"actions"_s, u"open"_s, u"reply"_s, u"snooze"_s, u"mute"_s, u"dismiss"_s}));
        const QJsonArray acts = items[2].toObject().value(u"items").toArray();
        QCOMPARE(acts.size(), 2);
        QCOMPARE(acts[1].toObject().value(u"action").toObject().value(u"args").toObject().value(u"key").toString(), u"no"_s);
        const QJsonArray snooze = items[5].toObject().value(u"items").toArray();
        QCOMPARE(ids(snooze), (QStringList{u"10min"_s, u"1hour"_s, u"tonight"_s, u"tomorrow"_s}));
        QVERIFY(!items[4].toObject().contains(u"enabled"));
        QCOMPARE(items[7].toObject().value(u"action").toObject().value(u"args").toObject().value(u"id").toString(), u"42"_s);
    }

    void missingReplyAndActionsDimInPlace()
    {
        NotificationMenuInput in;
        in.id = 1;
        in.sender = "Updates";
        const QJsonArray items = parse(notificationMenu(in)).value(u"menu").toObject().value(u"items").toArray();
        QCOMPARE(items.size(), 8);
        QCOMPARE(items[2].toObject().value(u"enabled").toBool(true), false); // App actions
        QCOMPARE(items[4].toObject().value(u"enabled").toBool(true), false); // Reply
        QVERIFY(!items[2].toObject().contains(u"items"));
        QCOMPARE(items[7].toObject().value(u"enabled").toBool(true), true); // Dismiss always
    }

    void historyOneSlicePerApp()
    {
        std::vector<HistoryApp> apps{{"chat", "Chat", {{3, "Ann"}, {1, "Bob"}}}, {"mail", "Mail", {{2, "Invoice"}}}};
        const QJsonObject menu = parse(historyMenu(apps)).value(u"menu").toObject();
        QCOMPARE(menu.value(u"label").toString(), u"3 notifications"_s); // the hub shows the total
        const QJsonArray items = menu.value(u"items").toArray();
        QCOMPARE(ids(items), (QStringList{u"app:chat"_s, u"app:mail"_s}));
        QCOMPARE(items[0].toObject().value(u"badge").toString(), u"2"_s); // the count on the rim
        QCOMPARE(ids(items[0].toObject().value(u"items").toArray()), (QStringList{u"n3"_s, u"n1"_s}));
    }

    // LW-43: a notification that can neither run its default action nor
    // start anything is dimmed in the history pie, as Open is.
    void historyDimsWhatCannotOpen()
    {
        HistoryApp chat{"chat", "Chat", {{3, "Ann"}, {1, "Bob"}}};
        chat.notOpenable = {1};
        const QJsonArray leaves = parse(historyMenu({chat})).value(u"menu").toObject().value(u"items").toArray()[0].toObject().value(u"items").toArray();
        QVERIFY(!leaves[0].toObject().contains(u"enabled")); // Ann opens
        QCOMPARE(leaves[1].toObject().value(u"enabled").toBool(true), false); // Bob cannot
    }

    void escapesControlCharacters()
    {
        QCOMPARE(jsonString("a\nb\x01"), std::string("\"a\\nb\\u0001\""));
    }
};

QTEST_GUILESS_MAIN(MenusTest)
#include "menus_test.moc"
