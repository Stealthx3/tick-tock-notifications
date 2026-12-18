// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "menus.h"

#include <algorithm>
#include <cstdio>

namespace ticktock::notifications
{

std::string jsonString(const std::string &s)
{
    std::string out = "\"";
    for (const unsigned char c : s) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            } else {
                out += char(c);
            }
        }
    }
    return out + "\"";
}

namespace
{
struct Item {
    std::string id;
    std::string label;
    std::string icon;
    std::string description;
    std::string badge; ///< at most 4 characters (menu model)
    bool enabled = true;
    bool pull = false; ///< destructive: pulled past the rim (rules 2.14, 2.29)
    std::string type; ///< leaf: the action type
    std::vector<std::pair<std::string, std::string>> args;
    std::vector<Item> items;
};

std::string write(const Item &it)
{
    std::string s = "{\"id\":" + jsonString(it.id) + ",\"label\":" + jsonString(it.label);
    if (!it.icon.empty()) {
        s += ",\"icon\":" + jsonString(it.icon);
    }
    if (!it.description.empty()) {
        s += ",\"description\":" + jsonString(it.description);
    }
    if (!it.badge.empty()) {
        s += ",\"badge\":" + jsonString(it.badge);
    }
    if (it.pull) {
        s += ",\"control\":{\"type\":\"pull\"}";
    }
    if (!it.enabled) {
        s += ",\"enabled\":false";
    }
    if (!it.items.empty()) {
        s += ",\"items\":[";
        for (std::size_t i = 0; i < it.items.size(); ++i) {
            s += (i ? "," : "") + write(it.items[i]);
        }
        s += "]";
    } else if (!it.type.empty()) {
        s += ",\"action\":{\"type\":" + jsonString(it.type) + ",\"args\":{";
        for (std::size_t i = 0; i < it.args.size(); ++i) {
            s += (i ? "," : "") + jsonString(it.args[i].first) + ":" + jsonString(it.args[i].second);
        }
        s += "}}";
    }
    return s + "}";
}

std::string document(const Item &root)
{
    return "{\"format\":\"org.ticktock.menu\",\"version\":2,\"menu\":" + write(root) + "}";
}

Item leaf(std::string id, std::string label, std::string icon, std::string type, std::vector<std::pair<std::string, std::string>> args, bool enabled = true)
{
    Item it;
    it.id = std::move(id);
    it.label = std::move(label);
    it.icon = std::move(icon);
    it.type = std::move(type);
    it.args = std::move(args);
    it.enabled = enabled;
    return it;
}
// The slices in the person's order. As tick-tock-themes' PieLayout::load:
// an entry that cannot be shown (unknown or repeated) keeps its place as a
// gap, so every other slice keeps its direction; extra slots are cut; with no
// slice, or without the fixed Dismiss, the default stays. A gap is a blank,
// disabled slot (PLACEHOLDER until the engine has true gaps).
std::vector<Item> arrange(const std::vector<Item> &slices, const std::vector<std::string> &layout)
{
    std::vector<Item> out;
    std::vector<std::string> used;
    int gaps = 0;
    for (const std::string &entry : layout) {
        if (out.size() == slices.size()) {
            break;
        }
        const std::string id = entry.rfind("item:", 0) == 0 ? entry.substr(5) : std::string();
        const auto it = std::find_if(slices.begin(), slices.end(), [&](const Item &i) {
            return i.id == id;
        });
        if (it != slices.end() && std::find(used.begin(), used.end(), id) == used.end()) {
            used.push_back(id);
            out.push_back(*it);
            continue;
        }
        Item gap;
        gap.id = "gap-" + std::to_string(++gaps);
        gap.label = " ";
        gap.enabled = false;
        out.push_back(gap);
    }
    return std::find(used.begin(), used.end(), "dismiss") == used.end() ? slices : out;
}
} // namespace

const std::vector<std::string> &snoozeChoices()
{
    static const std::vector<std::string> choices{"10min", "1hour", "tonight", "tomorrow"};
    return choices;
}

std::string notificationMenu(const NotificationMenuInput &in)
{
    const std::string id = std::to_string(in.id);
    const bool live = !in.expired;
    Item root;
    root.id = "notification";
    root.label = in.sender;

    root.items.push_back(leaf("copy", "Copy", "tt-copy", "notification.copy", {{"id", id}}));
    root.items.push_back(leaf("settings", "Settings", "tt-settings", "notification.settings", {{"id", id}}, in.configurable));

    // App actions: the app's own actions as a ring; with none, dimmed in place.
    Item actions;
    actions.id = "actions";
    actions.label = "App actions";
    // The icon set's App actions (artbook edition 5.17, p. 18).
    actions.icon = "tt-widgetactions";
    if (live && !in.actions.empty()) {
        for (std::size_t i = 0; i < in.actions.size(); ++i) {
            actions.items.push_back(leaf("action-" + std::to_string(i), in.actions[i].label, {}, "notification.action", {{"id", id}, {"key", in.actions[i].key}}));
        }
    } else {
        actions.type = "notification.action";
        actions.args = {{"id", id}};
        actions.enabled = false;
    }
    root.items.push_back(actions);

    root.items.push_back(leaf("open", "Open", "tt-open", "notification.open", {{"id", id}}, in.hasOpen));
    root.items.push_back(leaf("reply", in.replyLabel.empty() ? "Reply" : in.replyLabel, "tt-reply", "notification.reply", {{"id", id}}, in.hasReply && live));

    Item snooze;
    snooze.id = "snooze";
    snooze.label = "Snooze";
    snooze.icon = "tt-timer"; // the icon set's Snooze (artbook edition 5.17, p. 19)
    const char *labels[] = {"10 min", "1 hour", "Tonight", "Tomorrow"};
    for (std::size_t i = 0; i < snoozeChoices().size(); ++i) {
        snooze.items.push_back(leaf(snoozeChoices()[i], labels[i], {}, "notification.snooze", {{"id", id}, {"choice", snoozeChoices()[i]}}));
    }
    root.items.push_back(snooze);

    Item mute = leaf("mute", "Mute app", "tt-mute", "notification.mute", {{"id", id}});
    mute.description = in.app;
    root.items.push_back(mute);
    // Destructive (maintainer, 2026-12-05): pulled past the rim, so a plain
    // click never dismisses.
    Item dismiss = leaf("dismiss", "Dismiss", "tt-close", "notification.dismiss", {{"id", id}});
    dismiss.pull = true;
    root.items.push_back(dismiss);
    root.items = arrange(root.items, in.layout);
    return document(root);
}

std::string historyMenu(const std::vector<HistoryApp> &apps)
{
    std::size_t total = 0;
    for (const HistoryApp &a : apps) {
        total += a.notifications.size();
    }
    Item root;
    root.id = "history";
    root.label = std::to_string(total) + (total == 1 ? " notification" : " notifications");
    root.description = "History";
    for (const HistoryApp &a : apps) {
        Item app;
        app.id = "app:" + a.app;
        app.label = a.label.empty() ? a.app : a.label;
        // The count on the slice's rim (plate nt-history), at most 4 characters.
        app.badge = a.notifications.size() > 999 ? "999+" : std::to_string(a.notifications.size());
        app.icon = a.icon; // the app's slice shows its icon (plate nt-history)
        for (const auto &[nid, title] : a.notifications) {
            const bool openable = std::find(a.notOpenable.begin(), a.notOpenable.end(), nid) == a.notOpenable.end();
            app.items.push_back(leaf("n" + std::to_string(nid), title.empty() ? app.label : title, {}, "history.open", {{"id", std::to_string(nid)}}, openable));
        }
        root.items.push_back(app);
    }
    return document(root);
}

} // namespace ticktock::notifications
