// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The notification pie (rule 6.5, plate p. 138) and the history pie (rule
// 6.7, plate p. 139) as menu documents in tick-tock-pie-engine's format
// (docs/menu-model.md, version 2).
//
// The notification pie is a fan on the pill's top edge, its slices left to
// right: Copy, Settings, App actions, Open, Reply, Snooze, Mute app, Dismiss.
// The fan's first slice is at the far left, so the document lists them in
// that order. Reply and App actions come from the app; when it has none they
// stay in place, dimmed (rule 6.5; decision log "Missing items dim in place").

#pragma once

#include <string>
#include <vector>

namespace ticktock::notifications
{

struct AppAction {
    std::string key; ///< the action's key on the wire (ActionInvoked)
    std::string label;
};

struct NotificationMenuInput {
    unsigned id = 0;
    std::string sender; ///< the hub names the sender (rule 6.5)
    std::string app; ///< for Mute app's description
    std::vector<AppAction> actions; ///< the app's actions, in its order
    bool hasReply = false;
    std::string replyLabel;
    bool hasOpen = true; ///< a live default action, or the app to open (the caller decides)
    bool configurable = true;
    bool expired = false; ///< the app closed it: its actions are gone
    /// The person's arrangement, ticktockrc [Layouts] notification
    /// (tick-tock-themes docs/pie-layouts.md): "item:<id>" or "empty", slot i
    /// being the i-th slice from the fan's start. Empty: the default.
    std::vector<std::string> layout;
};

/// Action types the pies report (args: `id`, and `key` or `choice`):
/// notification.copy, .settings, .action, .open, .reply, .snooze, .mute,
/// .dismiss; history.open (args `id`).
std::string notificationMenu(const NotificationMenuInput &in);

/// Snooze's four choices (rule 6.5), in order: their ids for .snooze's
/// `choice`.
const std::vector<std::string> &snoozeChoices();

struct HistoryApp {
    std::string app; ///< the app's key
    std::string label; ///< its name
    std::vector<std::pair<unsigned, std::string>> notifications; ///< id, title; newest first
    std::string icon; ///< its icon's name; empty: the label stands in
    /// Ids that cannot be opened (no live default action and nothing to
    /// launch): their leaves are dimmed, as Open is (LW-43).
    std::vector<unsigned> notOpenable;
};

/// One slice per app with its count; the hub shows the total. Aiming an
/// app fans its notifications out (a submenu).
std::string historyMenu(const std::vector<HistoryApp> &apps);

/// JSON string escaping (no external JSON library in the core).
std::string jsonString(const std::string &s);

} // namespace ticktock::notifications
