// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "lifecycle.h"

#include <algorithm>
#include <cctype>

namespace ticktock::notifications
{

namespace
{
bool newerFirst(const Entry *a, const Entry *b)
{
    if (a->arrived != b->arrived) {
        return a->arrived > b->arrived;
    }
    return a->order > b->order;
}
} // namespace

const char *kindName(Kind kind)
{
    switch (kind) {
    case Kind::Plain:
        return "plain";
    case Kind::Reminder:
        return "reminder";
    case Kind::Download:
        return "download";
    case Kind::Call:
        return "call";
    }
    return "plain";
}

const char *phaseName(Phase phase)
{
    switch (phase) {
    case Phase::Showing:
        return "showing";
    case Phase::Docked:
        return "docked";
    case Phase::Snoozed:
        return "snoozed";
    }
    return "showing";
}

Ms clampHideDelay(Ms delay)
{
    if (delay < 0) {
        return untilDismissed;
    }
    return std::clamp(delay, minHideDelay, maxHideDelay);
}

Ms hideDelayFromPlasma(Ms popupTimeout)
{
    if (popupTimeout >= plasmaMaxPopupTimeout) {
        return untilDismissed;
    }
    return std::clamp(popupTimeout, minHideDelay, maxHideDelay);
}

Ms plasmaPopupTimeout(Ms hideDelay)
{
    const Ms delay = clampHideDelay(hideDelay);
    return delay == untilDismissed ? plasmaMaxPopupTimeout : delay;
}

std::optional<Ms> parseHideDelay(std::string_view text)
{
    std::string s;
    for (const char c : text) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            s += char(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    if (s == "until-dismissed" || s == "never") {
        return untilDismissed;
    }
    if (!s.empty() && s.back() == 's') {
        s.pop_back();
    }
    if (s.empty()) {
        return std::nullopt;
    }
    // Digits with at most one point; no signs, exponents or locales.
    double whole = 0, scale = 0;
    for (const char c : s) {
        if (c == '.') {
            if (scale > 0) {
                return std::nullopt;
            }
            scale = 1;
        } else if (c >= '0' && c <= '9') {
            if (scale > 0) {
                scale /= 10;
                whole += (c - '0') * scale;
            } else {
                whole = whole * 10 + (c - '0');
            }
        } else {
            return std::nullopt;
        }
        if (whole > 1e9) {
            return std::nullopt;
        }
    }
    if (s == ".") {
        return std::nullopt;
    }
    return clampHideDelay(Ms(whole * 1000 + 0.5));
}

void Lifecycle::setHideDelay(Ms delay)
{
    m_hideDelay = clampHideDelay(delay);
}

void Lifecycle::setAppHideDelay(const std::string &app, std::optional<Ms> delay)
{
    if (delay) {
        m_appDelay[app] = clampHideDelay(*delay);
    } else {
        m_appDelay.erase(app);
    }
}

Ms Lifecycle::delayFor(const std::string &app) const
{
    const auto it = m_appDelay.find(app);
    return it != m_appDelay.end() ? it->second : m_hideDelay;
}

void Lifecycle::setMuted(const std::string &app, bool muted)
{
    if (muted) {
        m_muted.insert(app);
    } else {
        m_muted.erase(app);
    }
}

namespace
{
// Several from one app share a bead (rule 6.8), except an incoming call: it
// keeps a bead of its own, with its ring and buttons, whatever else that app
// shows (KDE Connect brings a phone's calls and its other notifications
// under one app), and only it breaks through a fullscreen app.
bool shareBead(const Entry &a, const Entry &b)
{
    return a.id == b.id || (a.app == b.app && a.kind != Kind::Call && b.kind != Kind::Call);
}
} // namespace

bool Lifecycle::isHeld(Id id) const
{
    const Entry *e = find(id);
    if (!e) {
        return false;
    }
    for (const auto &[otherId, count] : m_holds) {
        if (count <= 0) {
            continue;
        }
        const Entry *o = find(otherId);
        if (o && (otherId == id || (o->phase == Phase::Showing && e->phase == Phase::Showing && shareBead(*o, *e)))) {
            return true;
        }
    }
    return false;
}

bool Lifecycle::counts(const Entry &e) const
{
    return e.phase == Phase::Showing && e.delay > 0 && !m_recallOpen && !isHeld(e.id);
}

Ms Lifecycle::remainingAt(const Entry &e, Ms now) const
{
    if (!counts(e)) {
        return e.remaining;
    }
    return std::max<Ms>(0, e.remaining - (now - e.since));
}

void Lifecycle::settle(Entry &e, Ms now)
{
    e.remaining = remainingAt(e, now);
    e.since = now;
}

std::vector<Entry *> Lifecycle::sameBead(const Entry &e)
{
    std::vector<Entry *> out;
    for (auto &[id, o] : m_entries) {
        if (o.phase == Phase::Showing && shareBead(o, e)) {
            out.push_back(&o);
        }
    }
    return out;
}

void Lifecycle::arrive(Entry &e, Ms now)
{
    e.phase = Phase::Showing;
    e.arrived = now;
    e.order = ++m_order;
    e.delay = (e.persistent || e.kind == Kind::Call) ? untilDismissed : delayFor(e.app);
    // The arc never outlasts the app's own timeout (GUESS, open point).
    if (!e.persistent && e.kind != Kind::Call && !e.expired && e.expiresAt > now) {
        const Ms left = e.expiresAt - now;
        if (e.delay == untilDismissed || e.delay > left) {
            e.delay = left;
        }
    }
    e.remaining = e.delay;
    e.since = now;
    // Several from one app share a bead (rule 6.8), and with it the newest
    // one's arc: the older ones fold with it.
    for (Entry *o : sameBead(e)) {
        if (o == &e) {
            continue;
        }
        if (o->delay > 0 && e.delay > 0) {
            o->remaining = e.remaining;
            o->delay = e.delay;
            o->since = now;
        }
    }
}

Phase Lifecycle::add(const Incoming &in, Ms now)
{
    if (m_entries.count(in.id)) {
        replace(in, now);
        return m_entries[in.id].phase;
    }
    Entry &e = m_entries[in.id];
    e.id = in.id;
    e.app = in.app;
    e.kind = in.kind;
    e.persistent = in.persistent;
    e.expiresAt = in.expireAfter > 0 ? now + in.expireAfter : 0;
    const bool quiet = isMuted(in.app) || (m_dnd && !in.critical && in.kind != Kind::Call);
    if (quiet) {
        e.phase = Phase::Docked;
        e.arrived = now;
        e.order = ++m_order;
        e.delay = delayFor(in.app);
        e.remaining = 0;
        e.since = now;
    } else {
        arrive(e, now);
    }
    return e.phase;
}

void Lifecycle::addDocked(const Incoming &in, Ms now)
{
    if (m_entries.count(in.id)) {
        return;
    }
    Entry &e = m_entries[in.id];
    e.id = in.id;
    e.app = in.app;
    e.kind = in.kind;
    e.persistent = in.persistent;
    e.phase = Phase::Docked;
    e.arrived = now;
    e.order = ++m_order;
    e.delay = delayFor(in.app);
    e.remaining = 0;
    e.since = now;
}

void Lifecycle::replace(const Incoming &in, Ms now)
{
    auto it = m_entries.find(in.id);
    if (it == m_entries.end()) {
        add(in, now);
        return;
    }
    Entry &e = it->second;
    e.app = in.app;
    e.kind = in.kind;
    e.persistent = in.persistent;
    // A replacement is a new message: its timeout starts again.
    e.expiresAt = in.expireAfter > 0 ? now + in.expireAfter : 0;
    e.expired = false;
    const bool quiet = isMuted(in.app) || (m_dnd && !in.critical && in.kind != Kind::Call);
    if (quiet && e.phase != Phase::Showing) {
        e.arrived = now;
        e.order = ++m_order;
        return;
    }
    arrive(e, now);
}

void Lifecycle::setProgress(Id id, double progress, bool running)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end()) {
        return;
    }
    it->second.progress = std::clamp(progress, 0.0, 1.0);
    it->second.running = running;
}

void Lifecycle::remove(Id id)
{
    m_entries.erase(id);
    m_holds.erase(id);
}

void Lifecycle::hold(Id id, bool held, Ms now)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end()) {
        return;
    }
    for (Entry *o : sameBead(it->second)) {
        settle(*o, now);
    }
    settle(it->second, now);
    int &count = m_holds[id];
    count = std::max(0, count + (held ? 1 : -1));
    if (count == 0) {
        m_holds.erase(id);
    }
}

void Lifecycle::setRecallOpen(bool open, Ms now)
{
    for (auto &[id, e] : m_entries) {
        settle(e, now);
    }
    m_recallOpen = open;
}

void Lifecycle::snooze(Id id, Ms until, Ms now)
{
    auto it = m_entries.find(id);
    if (it == m_entries.end()) {
        return;
    }
    for (Entry *o : sameBead(it->second)) {
        settle(*o, now);
    }
    it->second.phase = Phase::Snoozed;
    it->second.snoozeUntil = until;
    m_holds.erase(id);
}

std::vector<Event> Lifecycle::tick(Ms now)
{
    std::vector<Event> events;
    for (auto &[id, e] : m_entries) {
        if (!e.expired && e.expiresAt > 0 && e.expiresAt <= now) {
            e.expired = true;
            events.push_back({Event::Expired, id});
        }
    }
    for (auto &[id, e] : m_entries) {
        if (e.phase == Phase::Snoozed && e.snoozeUntil <= now) {
            arrive(e, now);
            events.push_back({Event::Woke, id});
        }
    }
    for (auto &[id, e] : m_entries) {
        if (counts(e) && remainingAt(e, now) <= 0) {
            e.remaining = 0;
            e.since = now;
            e.phase = Phase::Docked;
            events.push_back({Event::Folded, id});
        }
    }
    // Too many beads for the screen: the oldest that may fold goes early.
    for (auto ids = earlyFold(); !ids.empty(); ids = earlyFold()) {
        for (Id id : ids) {
            Entry &e = m_entries[id];
            e.remaining = 0;
            e.since = now;
            e.phase = Phase::Docked;
            m_holds.erase(id);
            events.push_back({Event::Folded, id});
        }
    }
    return events;
}

std::vector<Id> Lifecycle::earlyFold() const
{
    if (m_maxBeads == 0) {
        return {};
    }
    const auto all = beads();
    if (all.size() <= m_maxBeads) {
        return {};
    }
    // Oldest first; the newest bead never folds early.
    for (std::size_t b = all.size() - 1; b > 0; --b) {
        bool canFold = true;
        for (Id id : all[b]) {
            const Entry &e = m_entries.at(id);
            if (e.kind == Kind::Call || isHeld(id)) {
                canFold = false;
                break;
            }
        }
        if (canFold) {
            return all[b];
        }
    }
    return {};
}

bool Lifecycle::overCap() const
{
    return !earlyFold().empty();
}

std::optional<Ms> Lifecycle::nextDue(Ms now) const
{
    std::optional<Ms> next;
    if (overCap()) {
        return now;
    }
    auto consider = [&next](Ms at) {
        if (!next || at < *next) {
            next = at;
        }
    };
    for (const auto &[id, e] : m_entries) {
        if (!e.expired && e.expiresAt > 0) {
            consider(e.expiresAt);
        }
        if (e.phase == Phase::Snoozed) {
            consider(e.snoozeUntil);
        } else if (counts(e)) {
            consider(now + remainingAt(e, now));
        }
    }
    return next;
}

bool Lifecycle::animating() const
{
    if (overCap()) {
        return true;
    }
    for (const auto &[id, e] : m_entries) {
        if (counts(e)) {
            return true;
        }
    }
    return false;
}

Ms Lifecycle::snoozedUntil(Id id) const
{
    const Entry *e = find(id);
    return e && e->phase == Phase::Snoozed ? e->snoozeUntil : 0;
}

const Entry *Lifecycle::find(Id id) const
{
    const auto it = m_entries.find(id);
    return it == m_entries.end() ? nullptr : &it->second;
}

double Lifecycle::fraction(Id id, Ms now) const
{
    const Entry *e = find(id);
    if (!e) {
        return 0;
    }
    if (e->phase == Phase::Docked) {
        return 0;
    }
    if (e->delay <= 0) {
        return 1; // a call, or until dismissed: a full ring
    }
    return std::clamp(double(remainingAt(*e, now)) / double(e->delay), 0.0, 1.0);
}

std::vector<std::vector<Id>> Lifecycle::beads() const
{
    std::vector<const Entry *> showing;
    for (const auto &[id, e] : m_entries) {
        if (e.phase == Phase::Showing) {
            showing.push_back(&e);
        }
    }
    std::sort(showing.begin(), showing.end(), newerFirst);
    std::vector<std::vector<Id>> out;
    std::map<std::string, std::size_t> index;
    for (const Entry *e : showing) {
        if (e->kind == Kind::Call) {
            out.push_back({e->id}); // a call's bead is its own (shareBead)
            continue;
        }
        const auto it = index.find(e->app);
        if (it == index.end()) {
            index[e->app] = out.size();
            out.push_back({e->id});
        } else {
            out[it->second].push_back(e->id);
        }
    }
    return out;
}

std::vector<Id> Lifecycle::waiting() const
{
    std::vector<const Entry *> docked;
    for (const auto &[id, e] : m_entries) {
        if (e.phase == Phase::Docked) {
            docked.push_back(&e);
        }
    }
    std::sort(docked.begin(), docked.end(), newerFirst);
    std::vector<Id> out;
    for (const Entry *e : docked) {
        out.push_back(e->id);
    }
    return out;
}

std::size_t Lifecycle::waitingCount() const
{
    return std::count_if(m_entries.begin(), m_entries.end(), [](const auto &p) {
        return p.second.phase == Phase::Docked;
    });
}

std::vector<Id> Lifecycle::recallList() const
{
    std::vector<const Entry *> list;
    for (const auto &[id, e] : m_entries) {
        if (e.phase != Phase::Snoozed) {
            list.push_back(&e);
        }
    }
    std::sort(list.begin(), list.end(), newerFirst);
    std::vector<Id> out;
    for (const Entry *e : list) {
        out.push_back(e->id);
    }
    return out;
}

std::vector<std::pair<std::string, std::vector<Id>>> Lifecycle::byApp() const
{
    std::vector<std::pair<std::string, std::vector<Id>>> out;
    std::map<std::string, std::size_t> index;
    for (Id id : recallList()) {
        const Entry *e = find(id);
        const auto it = index.find(e->app);
        if (it == index.end()) {
            index[e->app] = out.size();
            out.push_back({e->app, {id}});
        } else {
            out[it->second].second.push_back(id);
        }
    }
    return out;
}

std::vector<Id> Lifecycle::all() const
{
    std::vector<Id> out;
    for (const auto &[id, e] : m_entries) {
        out.push_back(id);
    }
    return out;
}

} // namespace ticktock::notifications
