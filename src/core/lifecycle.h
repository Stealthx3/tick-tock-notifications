// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The life of a notification (artbook rules 6.1 to 6.3, 6.6 and 6.8): it
// arrives as a bead and pill, its amber arc runs down for the hide delay
// (paused while it is hovered, aimed or its pie is open), then the pill folds
// into the bead and the bead docks on the recall button, where it waits until
// it is dismissed. Recall brings every waiting one back without a timer.
//
// Standard C++ only. Time is passed in (milliseconds on any steady clock), so
// every rule is tested without waiting. The lifecycle knows ids, apps, kinds
// and times; what a notification says lives with the renderer.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ticktock::notifications
{

using Ms = std::int64_t;
using Id = std::uint32_t;

/// Until dismissed: a hide delay with no countdown.
inline constexpr Ms untilDismissed = -1;
/// A per-app hide delay's range (ticktockrc [Notifications][Applications]
/// [<app>] HideDelay): 3 s to 1 min, or Until dismissed (shell settings
/// list; plan section 5.7). The hide delay for every app is Plasma's and
/// keeps Plasma's own range (setHideDelay).
inline constexpr Ms minHideDelay = 3000;
inline constexpr Ms maxHideDelay = 60000;
/// Into the per-app range: negative is Until dismissed; anything else is
/// clamped.
Ms clampHideDelay(Ms delay);
/// A hide delay as the settings file writes it: seconds ("5", "5s", "2.5"),
/// or "until-dismissed" ("never" too), any case, clamped. std::nullopt when
/// it cannot be read (the caller keeps its fallback).
std::optional<Ms> parseHideDelay(std::string_view text);

/// GUESS 5 s (shell settings list, "Notification hide delay": matching Plasma).
inline constexpr Ms defaultHideDelay = 5000;

// ---- Settings shared with Plasma (the maintainer's decision, 2026-12-25) ----
// The hide delay, Do not disturb and muted apps are Plasma's own settings
// (plasmanotifyrc), shared with the plain Plasma session. Tick-Tock's old
// keys (ticktockrc [Notifications]) are copied over once; until then they
// are still read where Plasma has no value of its own.

/// Plasma's longest popup timeout (plasmanotifyrc [Notifications]
/// PopupTimeout; the most its settings page offers, 2 min; it offers 1 s to
/// 2 min, a range the maintainer accepted on 2026-12-25). Plasma has no Until
/// dismissed: the copy of an old one for every app writes this. Until
/// dismissed stays only a per-app value.
inline constexpr Ms plasmaMaxPopupTimeout = 120000;
/// Plasma's PopupTimeout (ms) as the hide delay for every app: the countdown
/// as Plasma stores it, unchanged (120000 is 2 min). Only a value that is no
/// length at all (0 or less) gives Plasma's default, 5 s.
Ms hideDelayFromPlasma(Ms popupTimeout);
/// An old hide delay for every app as Plasma's PopupTimeout: the same
/// length; Until dismissed is Plasma's maximum.
Ms plasmaPopupTimeout(Ms hideDelay);

/// Where a setting that moved to Plasma is read from: Plasma's key when it
/// is set; else Tick-Tock's old key, but only while the copy has not run
/// (`moved`: ticktockrc [Notifications] MovedToPlasma) and the old key is
/// set; else Plasma's default. After the copy the old key is ignored: Plasma
/// removes its key when a setting goes back to its default, so "Plasma's key
/// unset" alone cannot tell "never copied" from "set back to the default".
template<typename T>
T foldedSetting(const std::optional<T> &plasma, bool moved, const std::optional<T> &old, const T &plasmaDefault)
{
    if (plasma) {
        return *plasma;
    }
    if (!moved && old) {
        return *old;
    }
    return plasmaDefault;
}

/// The kinds that share the one shape (rule 6.8). A group is not a kind of
/// its own: it is several notifications from one app sharing a bead.
enum class Kind {
    Plain,
    Reminder, ///< shows the event time where "now" usually is
    Download, ///< the usual countdown; progress fills the bead like glass
    Call, ///< no countdown: a full pulsing ring, Answer and Decline
};

enum class Phase {
    Showing, ///< a bead and pill on screen, its arc running down (or held)
    Docked, ///< folded into the bead and waiting on the recall button
    Snoozed, ///< out of sight until its snooze ends, then it arrives again
};

/// What the source says about a new notification.
struct Incoming {
    Id id = 0;
    std::string app; ///< the app's key: its desktop entry, or its name
    Kind kind = Kind::Plain;
    /// Critical urgency, or an app asking never to expire it (timeout 0):
    /// it stays until dismissed, whatever the hide delay (interpretation:
    /// Plasma does the same).
    bool persistent = false;
    /// The app's own timeout (expire_timeout above 0), or 0 for none. At that
    /// time it expires: it stays in recall, its actions dimmed, and its arc
    /// never runs longer than that (GUESS, as Plasma does; open point).
    Ms expireAfter = 0;
    /// Critical urgency: the only kind, with calls, that shows in Do not
    /// disturb (an app asking never to expire is quiet there, as in Plasma).
    bool critical = false;
};

struct Entry {
    Id id = 0;
    std::string app;
    Kind kind = Kind::Plain;
    bool persistent = false;
    Phase phase = Phase::Showing;
    Ms arrived = 0; ///< when it last arrived (newest first sorts by this)
    std::uint64_t order = 0; ///< arrival order, to break ties in `arrived`
    Ms delay = defaultHideDelay; ///< the countdown's full length, or untilDismissed
    Ms remaining = defaultHideDelay; ///< left on the arc at `since`
    Ms since = 0; ///< when `remaining` was measured
    Ms snoozeUntil = 0;
    double progress = -1; ///< 0 to 1 for a download; -1 none
    bool running = false; ///< a download still in progress
    Ms expiresAt = 0; ///< when the app's own timeout ends; 0 none
    bool expired = false; ///< the app's timeout ended
};

/// What a tick reports.
struct Event {
    enum Type {
        Folded, ///< the arc ran out: fold into the bead and dock
        Woke, ///< a snooze ended: it arrives again
        Expired, ///< the app's own timeout ended (it stays, actions dimmed)
    } type;
    Id id;
};

class Lifecycle
{
public:
    // ---- Settings (shell settings list, "Notification hide delay") --------
    /// For every app: Plasma's popup timeout as it is (any length above 0;
    /// Plasma offers 1 s to 2 min); negative is untilDismissed, 0 the
    /// default. Applies to new arrivals.
    void setHideDelay(Ms delay);
    Ms hideDelay() const { return m_hideDelay; }
    /// A per-app override, clamped the same way; std::nullopt removes it.
    void setAppHideDelay(const std::string &app, std::optional<Ms> delay);
    /// The delay a new notification from `app` gets.
    Ms delayFor(const std::string &app) const;
    /// Mute app (rule 6.5): its notifications go straight to recall, with no
    /// pill (interpretation).
    void setMuted(const std::string &app, bool muted);
    bool isMuted(const std::string &app) const { return m_muted.count(app) > 0; }
    /// Do not disturb (rule 6.6): new notifications go straight to recall;
    /// calls and critical ones still show (interpretation: Plasma lets
    /// critical ones through). One that only asks never to expire (timeout
    /// 0, as Plasma's own "Widget Removed") is quiet too: let through, it
    /// stayed on screen with no countdown.
    void setDoNotDisturb(bool on) { m_dnd = on; }
    bool doNotDisturb() const { return m_dnd; }
    /// At most this many beads show at once (the rows that fit on screen;
    /// 0: no cap). Past it, the oldest bead folds early to make room
    /// (maintainer's decision, 2026-12-01), on the next tick. A call, or a
    /// bead that is held (hovered, aimed, its pie open), never folds early.
    void setMaxBeads(std::size_t count) { m_maxBeads = count; }
    std::size_t maxBeads() const { return m_maxBeads; }
    /// More beads show than the cap allows, and one of them can fold.
    bool overCap() const;

    // ---- What the source reports -------------------------------------------
    /// A new notification. Returns its phase: Showing, or Docked when it went
    /// straight to recall. Several showing from one app share a bead
    /// (rule 6.8): they share the newest one's countdown.
    Phase add(const Incoming &in, Ms now);
    /// Straight to recall, as a quiet one does: what a restart brings back.
    void addDocked(const Incoming &in, Ms now);
    /// The app replaced it (same id): it arrives again, with a fresh arc
    /// (interpretation: Plasma shows a replaced notification again).
    void replace(const Incoming &in, Ms now);
    /// Download progress (0 to 1) and whether it still runs. Does not arrive
    /// again: the glass fills where the bead is (rule 6.8).
    void setProgress(Id id, double progress, bool running);
    /// Closed by the app, dismissed, or answered: gone.
    void remove(Id id);

    // ---- What people do ------------------------------------------------------
    /// Hovering, aiming or an open pie holds the arc (rule 6.2). Holds count:
    /// it runs again when every hold is released. A hold covers the whole
    /// bead (every notification of that app showing).
    void hold(Id id, bool held, Ms now);
    /// Recall open: every countdown waits, and the list shows them all
    /// without a timer (rule 6.6).
    void setRecallOpen(bool open, Ms now);
    bool recallOpen() const { return m_recallOpen; }
    /// Snooze (rule 6.5): out of sight until `until`, then it arrives again.
    void snooze(Id id, Ms until, Ms now);

    /// Advances time: folds what ran out, wakes what slept enough, expires
    /// what the app timed. The app's timeout runs on the wall clock: holds,
    /// recall and snoozes do not stop it.
    std::vector<Event> tick(Ms now);
    /// When the next thing happens on its own (for a timer), or nullopt.
    std::optional<Ms> nextDue(Ms now) const;
    /// An arc is running down on screen now (it needs redrawing as time
    /// passes), or a bead is over the cap and folds at once. Everything else
    /// that is due (a snooze, an app's timeout) only needs a timer at
    /// `nextDue`.
    bool animating() const;
    /// The snooze deadline of a snoozed one (0 otherwise).
    Ms snoozedUntil(Id id) const;

    // ---- What to draw --------------------------------------------------------
    const Entry *find(Id id) const;
    /// The arc: 1 when it arrives, 0 when it runs out. Calls and
    /// until-dismissed ones stay at 1 (a full ring).
    double fraction(Id id, Ms now) const;
    bool isHeld(Id id) const;
    /// One bead per app among those showing, newest bead first; each bead's
    /// ids newest first (the first one's pill is the one shown). An incoming
    /// call has a bead of its own.
    std::vector<std::vector<Id>> beads() const;
    /// Docked ones, newest first: the recall button's count (rule 6.3).
    std::vector<Id> waiting() const;
    std::size_t waitingCount() const;
    /// The recall list (rule 6.6): everything not dismissed and not snoozed,
    /// newest first (nearest the button).
    std::vector<Id> recallList() const;
    /// The history pie (rule 6.7): apps with notifications waiting, each with
    /// its ids newest first; apps in order of their newest notification.
    std::vector<std::pair<std::string, std::vector<Id>>> byApp() const;
    /// Every id, any phase.
    std::vector<Id> all() const;

private:
    bool counts(const Entry &e) const; ///< its arc runs down now
    Ms remainingAt(const Entry &e, Ms now) const;
    void settle(Entry &e, Ms now); ///< measures `remaining` at `now`
    void arrive(Entry &e, Ms now);
    std::vector<Entry *> sameBead(const Entry &e);
    /// The ids of the oldest bead that may fold early, or none.
    std::vector<Id> earlyFold() const;

    std::map<Id, Entry> m_entries;
    std::map<Id, int> m_holds;
    std::map<std::string, Ms> m_appDelay;
    std::set<std::string> m_muted;
    Ms m_hideDelay = defaultHideDelay;
    bool m_dnd = false;
    std::size_t m_maxBeads = 0;
    bool m_recallOpen = false;
    std::uint64_t m_order = 0;
};

const char *kindName(Kind kind);
const char *phaseName(Phase phase);

} // namespace ticktock::notifications
