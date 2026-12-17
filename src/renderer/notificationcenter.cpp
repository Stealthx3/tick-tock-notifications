// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notificationcenter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include <QColor>
#include <QDateTime>
#include <QLocale>

#include <menus.h>
#ifdef TICKTOCK_NOTIFICATIONS_PIE_LAYOUTS
#include <menuformat.h>
#endif

using namespace Qt::StringLiterals;
namespace tn = ticktock::notifications;

namespace
{
const QStringList kRoles{u"key"_s, u"nid"_s, u"id"_s,       u"ids"_s,      u"count"_s,      u"slot"_s,         u"app"_s,
                         u"appName"_s,   u"appIcon"_s,  u"letter"_s,   u"color"_s,    u"title"_s,      u"text"_s,         u"body"_s,
                         u"time"_s,      u"kind"_s,     u"phase"_s,    u"progress"_s,   u"running"_s,      u"docking"_s,
                         u"cx"_s,        u"cy"_s,        u"expired"_s,  u"actions"_s,    u"hasReply"_s,     u"replyLabel"_s,
                         u"replyPlaceholder"_s, u"replySubmit"_s, u"hasDefault"_s, u"image"_s, u"configurable"_s, u"cut"_s,
                         u"leaving"_s,   u"paused"_s,   u"upload"_s,   u"fresh"_s,    u"pushed"_s,
                         u"gone"_s};

tn::Kind kindFromString(const QString &s)
{
    if (s == u"reminder"_s) {
        return tn::Kind::Reminder;
    }
    if (s == u"download"_s) {
        return tn::Kind::Download;
    }
    if (s == u"call"_s) {
        return tn::Kind::Call;
    }
    return tn::Kind::Plain;
}

// GUESS: the fold and the dock together. The motion brief gives the bead's
// fade at the recall button, 160 ms authored (320 ms shown); the fold before
// it is not timed anywhere, so it gets the same.
constexpr int kFoldMs = 320;
constexpr int kDockMs = 320;
constexpr int kFadeMs = 320; // the bead fading on the recall button (motion brief)
} // namespace

NotificationCenter::NotificationCenter(QObject *parent)
    : QObject(parent)
    , m_beads(kRoles)
    , m_recall(kRoles)
{
    m_elapsed.start();
    m_ticker.setInterval(50);
    connect(&m_ticker, &QTimer::timeout, this, &NotificationCenter::frame);
    m_wake.setSingleShot(true);
    connect(&m_wake, &QTimer::timeout, this, &NotificationCenter::step);
    m_leave.setSingleShot(true);
    connect(&m_leave, &QTimer::timeout, this, &NotificationCenter::leavingDone);
    m_slide.setSingleShot(true);
    connect(&m_slide, &QTimer::timeout, this, &NotificationCenter::slideDone);
    m_minute.setInterval(30000);
    connect(&m_minute, &QTimer::timeout, this, [this] {
        rebaseSnoozes();
        rebuild();
    });
    m_minute.start();
}

tn::Ms NotificationCenter::now() const
{
    return m_manualClock ? m_manual : m_elapsed.elapsed();
}

qint64 NotificationCenter::wallNow() const
{
    return m_manualWall ? m_wall : QDateTime::currentMSecsSinceEpoch();
}

void NotificationCenter::setWallClock(qint64 msSinceEpoch)
{
    m_manualWall = true;
    m_wall = msSinceEpoch;
}

void NotificationCenter::rebaseSnoozes()
{
    // The monotonic clock stands still during a suspend; the wall clock does
    // not. A snooze set for 9:00 wakes at 9:00, however long the machine slept.
    bool due = false;
    for (auto it = m_snoozeWall.begin(); it != m_snoozeWall.end();) {
        const tn::Ms until = m_life.snoozedUntil(it.key());
        if (until == 0) {
            it = m_snoozeWall.erase(it);
            continue;
        }
        const tn::Ms byWall = now() + std::max<qint64>(0, it.value() - wallNow());
        if (byWall < until) {
            m_life.snooze(it.key(), byWall, now());
        }
        due = due || byWall <= now();
        ++it;
    }
    if (due && !m_manualClock) {
        step();
    } else {
        schedule();
    }
}

qint64 NotificationCenter::clock() const
{
    return now();
}

void NotificationCenter::advance(int ms)
{
    if (!m_manualClock) {
        m_manualClock = true;
        m_manual = m_elapsed.elapsed();
        m_ticker.stop();
        m_wake.stop();
    }
    // Step through due times so folds and docks happen in order.
    const tn::Ms target = m_manual + std::max(0, ms);
    while (true) {
        tn::Ms next = target;
        if (const auto due = m_life.nextDue(m_manual); due && *due < next) {
            next = std::max(*due, m_manual);
        }
        for (const Docking &d : std::as_const(m_docking)) {
            next = std::min(next, std::max(d.until, m_manual));
        }
        m_manual = next;
        step();
        if (m_manual >= target) {
            break;
        }
    }
}

// ---- Settings ---------------------------------------------------------------

int NotificationCenter::hideDelay() const
{
    return int(m_life.hideDelay());
}

void NotificationCenter::setHideDelay(int ms)
{
    if (ms == hideDelay()) {
        return;
    }
    m_life.setHideDelay(ms < 0 ? tn::untilDismissed : ms);
    Q_EMIT settingsChanged();
}

void NotificationCenter::setAppHideDelays(const QVariantMap &delays)
{
    for (auto it = m_appDelays.cbegin(); it != m_appDelays.cend(); ++it) {
        if (!delays.contains(it.key())) {
            m_life.setAppHideDelay(it.key().toStdString(), std::nullopt);
        }
    }
    for (auto it = delays.cbegin(); it != delays.cend(); ++it) {
        m_life.setAppHideDelay(it.key().toStdString(), it.value().toLongLong());
    }
    m_appDelays = delays;
    Q_EMIT settingsChanged();
}

void NotificationCenter::setMutedApps(const QStringList &apps)
{
    for (const QString &a : std::as_const(m_muted)) {
        m_life.setMuted(a.toStdString(), false);
    }
    for (const QString &a : apps) {
        m_life.setMuted(a.toStdString(), true);
    }
    m_muted = apps;
    Q_EMIT settingsChanged();
}

void NotificationCenter::setNotificationLayout(const QStringList &entries)
{
    if (entries != m_layoutEntries) {
        m_layoutEntries = entries;
        Q_EMIT settingsChanged();
    }
}

bool NotificationCenter::doNotDisturb() const
{
    return m_life.doNotDisturb();
}

void NotificationCenter::setDoNotDisturb(bool on)
{
    if (on == doNotDisturb()) {
        return;
    }
    m_life.setDoNotDisturb(on);
    Q_EMIT settingsChanged();
    Q_EMIT doNotDisturbChanged(on);
}

void NotificationCenter::setMotionScale(qreal s)
{
    if (qFuzzyCompare(s, m_motionScale)) {
        return;
    }
    m_motionScale = std::max<qreal>(0, s);
    Q_EMIT settingsChanged();
}

// ---- The anchor -------------------------------------------------------------

namespace
{
tn::Rect toRect(const QRectF &r)
{
    return {r.x(), r.y(), r.width(), r.height()};
}
QRectF fromRect(const tn::Rect &r)
{
    return {r.x, r.y, r.w, r.h};
}
} // namespace

QString NotificationCenter::edge() const
{
    return QString::fromLatin1(tn::edgeName(m_anchor.edge));
}

void NotificationCenter::setEdge(const QString &edge)
{
    const tn::Edge e = tn::edgeFromName(edge.toLatin1().constData());
    if (e == m_anchor.edge) {
        return;
    }
    m_anchor.edge = e;
    Q_EMIT anchorChanged();
    rebuild();
}

QRectF NotificationCenter::footprint() const
{
    return fromRect(m_anchor.footprint);
}

void NotificationCenter::setFootprint(const QRectF &r)
{
    if (r == footprint()) {
        return;
    }
    m_anchor.footprint = toRect(r);
    Q_EMIT anchorChanged();
    rebuild();
}

QRectF NotificationCenter::clockRect() const
{
    return fromRect(m_anchor.clock);
}

void NotificationCenter::setClockRect(const QRectF &r)
{
    if (r == clockRect()) {
        return;
    }
    m_anchor.clock = toRect(r);
    m_fallbackAnchor = false;
    applyMetrics();
    Q_EMIT anchorChanged();
    applyFit();
}

QRectF NotificationCenter::recallRect() const
{
    return fromRect(m_anchor.recall);
}

void NotificationCenter::setRecallRect(const QRectF &r)
{
    if (r == recallRect()) {
        return;
    }
    m_anchor.recall = toRect(r);
    Q_EMIT anchorChanged();
    rebuild();
}

void NotificationCenter::setAnchor(const QString &edge, const QRectF &footprint, const QRectF &clock, const QRectF &recall)
{
    tn::Anchor a;
    a.edge = tn::edgeFromName(edge.toLatin1().constData());
    a.footprint = toRect(footprint);
    a.clock = toRect(clock);
    a.recall = toRect(recall);
    if (a.edge == m_anchor.edge && footprint == this->footprint() && clock == clockRect() && recall == recallRect()) {
        return;
    }
    m_anchor = a;
    m_fallbackAnchor = false;
    applyMetrics();
    Q_EMIT anchorChanged();
    applyFit();
}

void NotificationCenter::useFallbackAnchor(qreal w, qreal h)
{
    m_anchor = tn::fallbackAnchor(w, h);
    m_fallbackAnchor = true;
    applyMetrics();
    Q_EMIT anchorChanged();
    applyFit();
}

// The sizes follow The Timepiece's clock, as it reports it; without it, the
// clock its screen rule would give. With no screen yet, the reference sizes.
void NotificationCenter::applyMetrics()
{
    if (m_screen.isEmpty()) {
        return;
    }
    // A capsule (the wide digital clock) by its thickness, as a round one.
    const double clock = tn::clockThickness(m_anchor.clock);
    const bool reported = !m_fallbackAnchor && clock > 0;
    m_metrics = tn::listMetrics(reported ? clock : tn::clockForScreen(m_screen.width(), m_screen.height()));
    m_base = m_metrics;
    m_zoom = recallOpen() || clearing() ? m_recallZoom : 1;
    if (m_zoom != 1) {
        // A pill never wider than most of the screen.
        m_metrics = tn::zoomed(m_metrics, m_zoom, 0.75 * m_screen.width());
    }
}

void NotificationCenter::setRecallZoom(qreal zoom)
{
    zoom = std::clamp<qreal>(zoom, 0.5, 3.0);
    if (zoom == m_recallZoom) {
        return;
    }
    // The same row stays at the button.
    const qreal rows = m_recallOffset / rowStep();
    m_recallZoom = zoom;
    applyMetrics();
    m_recallOffset = rows * rowStep();
    Q_EMIT anchorChanged();
    applyFit();
}

// PLACEHOLDER: how tall Clear all, Do not disturb and the "N more" count are
// beside an 84 px clock (NotificationLayer.qml).
static constexpr double kControlsHeight = 36;

void NotificationCenter::setScreenSize(const QSizeF &size)
{
    if (size == m_screen) {
        return;
    }
    m_screen = size;
    applyMetrics();
    Q_EMIT anchorChanged();
    applyFit();
}

// PLACEHOLDER: how much of the next row shows where the list goes on.
static double peekOf(double row)
{
    return row / 2;
}

int NotificationCenter::recallFit() const
{
    if (m_screen.isEmpty()) {
        return std::numeric_limits<int>::max();
    }
    // Past the last whole row: the cut-off row's peek, a gap, then the "N
    // more" count, whole.
    const double beyond = std::max(m_metrics.bead, m_metrics.pillThickness) / 2 + peekOf(rowStep()) + m_metrics.gap + kControlsHeight * m_metrics.scale + m_metrics.gap / 2;
    return tn::rowsThatFit(recallGeometry().list, m_screen.height(), beyond);
}

qreal NotificationCenter::maxRecallOffset() const
{
    const int total = int(m_life.recallList().size());
    const int fit = recallFit();
    return total > fit ? (total - fit) * rowStep() : 0;
}

int NotificationCenter::recallScroll() const
{
    return int(std::lround(m_recallOffset / rowStep()));
}

void NotificationCenter::setRecallOffset(qreal offset)
{
    const qreal to = std::clamp<qreal>(offset, 0, maxRecallOffset());
    if (qFuzzyCompare(to + 1, m_recallOffset + 1)) {
        return;
    }
    m_recallOffset = to;
    rebuild();
}

void NotificationCenter::scrollRecallBy(qreal pixels)
{
    setRecallOffset(m_recallOffset + pixels);
}

void NotificationCenter::scrollRecall(int rows)
{
    // From the nearest whole row, so rows line up again after a drag.
    setRecallOffset((recallScroll() + rows) * rowStep());
}

void NotificationCenter::applyFit()
{
    m_life.setMaxBeads(m_screen.isEmpty() ? 0
                                          : std::size_t(tn::rowsThatFit(tn::listGeometry(m_anchor, m_base, m_screen.width(), m_screen.height()), m_screen.height(),
                                                                        std::max(m_base.bead, m_base.pillThickness) / 2)));
    settle();
}

void NotificationCenter::settle()
{
    if (m_life.overCap()) {
        step(); // folds the oldest at once, from where its bead stands
        return;
    }
    rebuild();
    schedule();
}

tn::ListGeometry NotificationCenter::geometry() const
{
    return tn::listGeometry(m_anchor, m_metrics, std::max(0.0, m_screen.width()), std::max(0.0, m_screen.height()));
}

tn::RecallGeometry NotificationCenter::recallGeometry() const
{
    return tn::recallGeometry(m_anchor, m_metrics, std::max(0.0, m_screen.width()), std::max(0.0, m_screen.height()), kControlsHeight * m_metrics.scale);
}

QPointF NotificationCenter::dockPoint() const
{
    const tn::ListGeometry g = geometry();
    return {g.dock.x, g.dock.y};
}

int NotificationCenter::pillSide() const
{
    return geometry().pillSide.x < 0 ? -1 : 1;
}

int NotificationCenter::pillGrowth() const
{
    return geometry().growY < 0 ? -1 : 1;
}

qreal NotificationCenter::fanStart() const
{
    return tn::spanStartFor(m_anchor.edge);
}

// ---- Rows -------------------------------------------------------------------

QVariantMap NotificationCenter::row(uint id, int slot, bool docking, const QPointF &at) const
{
    QVariantMap r = m_data.value(id);
    const tn::Entry *e = m_life.find(id);
    const QString app = r.value(u"app"_s).toString();
    const QString name = r.value(u"appName"_s).toString().isEmpty() ? app : r.value(u"appName"_s).toString();
    r[u"id"_s] = id;
    r[u"nid"_s] = id;
    r[u"slot"_s] = slot;
    r[u"docking"_s] = docking;
    r[u"cx"_s] = at.x();
    r[u"cy"_s] = at.y();
    r[u"appName"_s] = name;
    // The bead shows the app's icon on the app's color (rule 6.1). The icon
    // comes from the host (appIcon, a freedesktop icon name); the letter
    // stands in when there is none. The color is the icon's dominant color,
    // sampled once per app, else a hue made from the app's key (decided
    // 2026-12-01).
    r[u"letter"_s] = name.isEmpty() ? u"?"_s : name.left(1).toUpper();
    r[u"color"_s] = m_appColors.colorFor(app, r.value(u"appIcon"_s).toString()).name();
    r[u"kind"_s] = QString::fromLatin1(tn::kindName(e ? e->kind : tn::Kind::Plain));
    r[u"phase"_s] = QString::fromLatin1(tn::phaseName(e ? e->phase : tn::Phase::Docked));
    r[u"progress"_s] = e ? e->progress : -1.0;
    r[u"running"_s] = e ? e->running : false;
    // The time: "now" for the first minute, then the clock time; a reminder
    // shows the event time instead (rule 6.8).
    const QLocale locale;
    const qint64 eventTime = r.value(u"eventTime"_s).toLongLong();
    const qint64 created = r.value(u"created"_s).toLongLong();
    if (e && e->kind == tn::Kind::Reminder && eventTime > 0) {
        r[u"time"_s] = locale.toString(QDateTime::fromMSecsSinceEpoch(eventTime).time(), QLocale::ShortFormat);
    } else if (e && e->kind == tn::Kind::Reminder && created > 0) {
        // No event time from the app (no standard carries it; open point):
        // a time of day all the same, never "now" (plate nt-variants; NT-30).
        r[u"time"_s] = locale.toString(QDateTime::fromMSecsSinceEpoch(created).time(), QLocale::ShortFormat);
    } else if (created <= 0 || QDateTime::currentMSecsSinceEpoch() - created < 60000) {
        r[u"time"_s] = u"now"_s;
    } else {
        r[u"time"_s] = locale.toString(QDateTime::fromMSecsSinceEpoch(created).time(), QLocale::ShortFormat);
    }
    r[u"cut"_s] = 0.0; // recall sets it for a row at the band's edge
    r[u"leaving"_s] = -1; // clearRecall() sets it
    r[u"gone"_s] = false; // closeGap() sets it
    for (const QString &role : kRoles) {
        if (!r.contains(role)) {
            r[role] = QVariant();
        }
    }
    return r;
}

void NotificationCenter::setRecallSlideMs(int ms)
{
    ms = std::max(0, ms);
    if (ms == m_slideMs) {
        return;
    }
    m_slideMs = ms;
    Q_EMIT recallSlideMsChanged();
}

void NotificationCenter::findPushed(const std::vector<tn::Id> &list, double step)
{
    m_fresh.clear();
    const std::vector<tn::Id> before = std::exchange(m_recallBefore, list);
    const bool wasOpen = std::exchange(m_recallWasOpen, true);
    if (!wasOpen || m_slideMs <= 0 || before == list) {
        return;
    }
    QHash<uint, int> was;
    for (int i = 0; i < int(before.size()); ++i) {
        was[before[i]] = i;
    }
    // A newcomer takes the newest place: one that was not in the list, or one
    // its app replaced, which goes from its own place to the newest. Only
    // what they push slides; the gap of a row that went closes at once.
    int newcomers = 0;
    while (newcomers < int(list.size()) && (!was.contains(list[newcomers]) || was.value(list[newcomers]) > newcomers)) {
        // What follows in both lists in the same order has not come anew.
        const int old = was.value(list[newcomers], -1);
        if (old >= 0) {
            const bool overtook = std::any_of(list.begin() + newcomers + 1, list.end(), [&](tn::Id id) {
                return was.contains(id) && was.value(id) < old;
            });
            if (!overtook) {
                break;
            }
        }
        ++newcomers;
    }
    if (newcomers == 0) {
        return;
    }
    ++m_pushSerial;
    m_pushingNow = true;
    int farthest = 0;
    for (int i = 0; i < int(list.size()); ++i) {
        if (!was.contains(list[i])) {
            m_fresh << list[i];
            continue;
        }
        const int rows = i - was.value(list[i]);
        if (rows != 0 && (i < newcomers || rows > 0)) {
            m_pushed[list[i]] = QPointF(m_pushSerial, rows * step);
            farthest = std::max(farthest, rows);
        }
    }
    const bool sliding = recallSliding();
    m_slideRows += farthest;
    if (m_slideRows > 0) {
        m_slide.start(m_slideMs + 50); // the last frame may come late
    }
    if (recallSliding() != sliding) {
        Q_EMIT recallSlidingChanged(); // before the rows move
    }
}

void NotificationCenter::closeGap(const std::vector<tn::Id> &was, const std::vector<tn::Id> &list, double step, double scrolled, const QRectF &bandWas,
                                  const QList<QVariantMap> &drawnWas)
{
    // A row leaves the open list: dismissed, closed by its app or snoozed
    // (maintainer, 2026-12-17). It fades out where it was drawn while the
    // others close its gap by sliding, as they make room for a newcomer.
    // Clear all has a way of its own.
    if (m_slideMs <= 0 || m_clearingAll || was.empty()) {
        return;
    }
    QSet<uint> now;
    for (tn::Id id : list) {
        now.insert(id);
    }
    // One that came back while it faded is a row again.
    m_fadingRows.erase(std::remove_if(m_fadingRows.begin(), m_fadingRows.end(),
                                      [&](const QVariantMap &r) {
                                          return now.contains(r.value(u"nid"_s).toUInt());
                                      }),
                       m_fadingRows.end());
    QSet<uint> gone;
    for (tn::Id id : was) {
        if (!now.contains(id)) {
            gone.insert(id);
        }
    }
    if (gone.isEmpty()) {
        return;
    }
    // Only a row in sight has something to fade.
    for (const QVariantMap &r : drawnWas) {
        if (gone.contains(r.value(u"nid"_s).toUInt()) && !r.value(u"gone"_s).toBool()) {
            QVariantMap f = r;
            f[u"gone"_s] = true;
            m_fadingRows << f;
        }
    }
    QHash<uint, int> at;
    for (int i = 0; i < int(was.size()); ++i) {
        at[was[i]] = i;
    }
    // Each row's way, from where it was drawn to its place now. Usually the
    // older ones move one place toward the recall button; scrolled to the
    // oldest, the list can't go past its end, so the newer ones move the
    // other way (`scrolled`).
    const int serial = m_pushSerial + 1;
    bool moved = false;
    for (int i = 0; i < int(list.size()); ++i) {
        if (!at.contains(list[i])) {
            continue;
        }
        const double by = step * (i - at.value(list[i])) + scrolled;
        if (std::abs(by) < 0.5) {
            continue;
        }
        m_pushed[list[i]] = QPointF(serial, by);
        moved = true;
    }
    if (moved) {
        m_pushSerial = serial;
        m_pushingNow = true;
    }
    const bool sliding = recallSliding();
    // A band that gets shorter does so when the rows are in: the last one
    // is not cut on its way.
    m_bandHeld = m_gapSliding ? m_bandHeld.united(bandWas) : bandWas;
    m_gapSliding = true; // the last row too: it fades
    m_slide.start(m_slideMs + 50); // the last frame may come late
    if (recallSliding() != sliding) {
        Q_EMIT recallSlidingChanged(); // before the rows move
    }
}

void NotificationCenter::slideDone()
{
    m_slide.stop();
    if (m_slideRows == 0 && !m_gapSliding) {
        return;
    }
    m_slideRows = 0;
    m_gapSliding = false;
    m_bandHeld = QRectF();
    m_fadingRows.clear();
    Q_EMIT recallSlidingChanged();
    rebuild();
}

QHash<QString, NotificationCenter::Said> NotificationCenter::saidBy(uint id) const
{
    QHash<QString, Said> out;
    for (const KeyedListModel *model : {&m_beads, &m_recall}) {
        for (const QVariantMap &r : model->rows()) {
            if (r.value(u"ids"_s).toList().contains(id)) {
                out[r.value(u"key"_s).toString()] = {{r.value(u"title"_s).toString(), r.value(u"text"_s).toString(), r.value(u"body"_s).toString()},
                                                           m_life.fraction(r.value(u"nid"_s).toUInt(), now())};
            }
        }
    }
    return out;
}

QString NotificationCenter::beadGroup(uint id) const
{
    // An app's bead, or a call's own (Lifecycle::beads).
    const QVariantMap &n = m_data.value(id);
    const QString app = n.value(u"app"_s).toString();
    return n.value(u"kind"_s).toString() == u"call"_s ? u"%1\ncall %2"_s.arg(app).arg(id) : app;
}

void NotificationCenter::rebuild()
{
    const tn::ListGeometry g = geometry();
    QList<QVariantMap> beadRows;
    const auto beads = m_life.beads();
    for (int slot = 0; slot < int(beads.size()); ++slot) {
        const auto &ids = beads[slot];
        const uint id = ids.front();
        const QString app = beadGroup(id);
        QString key = m_beadKeys.value(app);
        if (key.isEmpty()) {
            key = u"b%1"_s.arg(++m_keySerial);
            m_beadKeys[app] = key;
        }
        const tn::Point c = tn::beadCenter(g, slot);
        QVariantMap r = row(id, slot, false, {c.x, c.y});
        QVariantList all;
        for (tn::Id i : ids) {
            all << i;
        }
        r[u"key"_s] = key;
        r[u"ids"_s] = all;
        r[u"count"_s] = int(ids.size());
        if (ids.size() > 1) {
            // "Mail · 4 new" over "Ben, Priya and 2 others" (plate nt-variants).
            QStringList who;
            for (tn::Id i : ids) {
                const QString t = m_data.value(i).value(u"title"_s).toString();
                if (!t.isEmpty() && !who.contains(t)) {
                    who << t;
                }
            }
            r[u"title"_s] = u"%1 · %2 new"_s.arg(r.value(u"appName"_s).toString()).arg(ids.size());
            if (who.size() > 2) {
                // NT-29: "and 1 other", "and 2 others" (plate nt-variants).
                const qsizetype rest = who.size() - 2;
                r[u"text"_s] = rest == 1 ? u"%1, %2 and %3"_s.arg(who.at(0), who.at(1), who.at(2))
                                         : u"%1, %2 and %3 others"_s.arg(who.at(0), who.at(1)).arg(rest);
            } else if (!who.isEmpty()) {
                r[u"text"_s] = who.join(u" and "_s);
            }
        }
        beadRows << r;
    }
    // Apps with no bead showing give up their key.
    for (auto it = m_beadKeys.begin(); it != m_beadKeys.end();) {
        bool showing = false;
        for (const auto &ids : beads) {
            if (beadGroup(ids.front()) == it.key()) {
                showing = true;
                break;
            }
        }
        it = showing ? std::next(it) : m_beadKeys.erase(it);
    }
    for (const Docking &d : std::as_const(m_docking)) {
        QVariantMap r = row(d.id, -1, true, d.from);
        QVariantList all;
        for (uint i : d.ids) {
            all << i;
        }
        r[u"key"_s] = d.key;
        r[u"ids"_s] = all;
        r[u"count"_s] = int(d.ids.size());
        beadRows << r;
    }
    m_beads.setRows(beadRows);

    QList<QVariantMap> recallRows;
    m_recallMore = 0;
    if (clearing()) {
        recallRows = m_leaving;
    } else if (m_life.recallOpen()) {
        // Clear all and Do not disturb are next to the recall button, then
        // the newest (maintainer, 2026-12-16).
        const tn::RecallGeometry rg = recallGeometry();
        const tn::ListGeometry &g = rg.list;
        // One continuous list (maintainer's decision, 2026-12-01): rows move
        // with the offset, and a row at the band's edge is cut off there.
        const auto list = m_life.recallList();
        const std::vector<tn::Id> listWas = m_recallBefore;
        const QRectF bandWas = m_recallBand;
        const QList<QVariantMap> drawnWas = m_recall.rows();
        findPushed(list, g.step.y);
        const int total = int(list.size());
        const int fit = recallFit();
        const double rowPx = rowStep();
        const double sign = g.step.y < 0 ? -1 : 1;
        const double half = std::max(m_metrics.bead, m_metrics.pillThickness) / 2; // the bead is the taller
        const bool more = total > fit;
        const qreal offsetWas = m_recallOffset;
        m_recallOffset = std::clamp<qreal>(m_recallOffset, 0, maxRecallOffset());
        const int shown = std::max(1, std::min(total, fit));
        const double nearY = rg.nearEdge;
        const double farY = g.first.y + g.step.y * (shown - 1) + sign * (half + (more ? peekOf(rowPx) : 0));
        const double lo = std::min(nearY, farY), hi = std::max(nearY, farY);
        const double width = m_screen.isEmpty() ? 1e6 : m_screen.width();
        m_recallBand = QRectF(0, lo, width, hi - lo);
        closeGap(listWas, list, g.step.y, -sign * (m_recallOffset - offsetWas), bandWas, drawnWas);
        if (m_gapSliding) {
            m_recallBand = m_recallBand.united(m_bandHeld);
        }
        m_recallControls = QPointF(rg.controls.x, rg.controls.y);
        m_recallMoreAt = QPointF(g.first.x, farY + sign * (m_metrics.gap + kControlsHeight * m_metrics.scale / 2));
        for (int i = 0; i < total; ++i) {
            const double y = g.first.y + g.step.y * i - sign * m_recallOffset;
            const double top = std::max(lo, y - half), bottom = std::min(hi, y + half);
            const double seen = (bottom - top) / (2 * half);
            // Not wholly shown past the far end: still to come ("N more").
            if (sign * (y + sign * half - farY) > 0.5) {
                ++m_recallMore;
            }
            // Pushed past the far edge, it is drawn until it has got there.
            const bool pushedOut = seen <= 0 && sign * (y - farY) > 0 && sign * (y - farY) < half + m_slideRows * rowPx;
            if (seen <= 0 && !pushedOut) {
                continue;
            }
            QVariantMap r = row(list[i], i, false, {g.first.x, y});
            r[u"key"_s] = u"r%1"_s.arg(list[i]);
            r[u"ids"_s] = QVariantList{list[i]};
            r[u"count"_s] = 1;
            r[u"cut"_s] = std::clamp(1 - seen, 0.0, 1.0);
            r[u"fresh"_s] = m_fresh.contains(list[i]);
            r[u"pushed"_s] = m_pushed.value(list[i]);
            recallRows << r;
        }
        // Gone from the list: drawn where they were while they fade.
        recallRows << m_fadingRows;
    }
    m_recall.setRows(recallRows);
    m_pushingNow = false;
    Q_EMIT changed();
}

void NotificationCenter::schedule()
{
    if (m_manualClock) {
        return;
    }
    // Redraw at 20 Hz (or by the steps from outside) only while an arc
    // visibly runs down or a bead docks.
    // Anything else that is due (a snooze, an app's timeout, a held arc's
    // fold once let go) gets one timer for when it is due: a snooze until
    // tomorrow must not keep the process (and the recall file's save) busy.
    m_drawing = m_life.animating() || !m_docking.isEmpty();
    if (m_drawing && !m_steppedOutside) {
        m_wake.stop();
        if (!m_ticker.isActive()) {
            m_ticker.start();
        }
        return;
    }
    m_ticker.stop();
    // Stepped from outside too: those steps may wait for a screen that asks
    // for no frames, and what is due must not.
    auto due = m_life.nextDue(now());
    for (const Docking &d : std::as_const(m_docking)) {
        due = std::min(due.value_or(d.until), d.until);
    }
    if (due) {
        const qint64 in = std::clamp<qint64>(*due - now(), 0, std::numeric_limits<int>::max());
        m_wake.start(int(in));
    } else {
        m_wake.stop();
    }
}

void NotificationCenter::setSteppedOutside(bool on)
{
    if (on == m_steppedOutside) {
        return;
    }
    m_steppedOutside = on;
    Q_EMIT steppedOutsideChanged();
    schedule();
}

void NotificationCenter::frame()
{
    if (!m_drawing) {
        return;
    }
    const auto due = m_life.nextDue(now());
    if (!m_docking.isEmpty() || (due && *due <= now())) {
        step();
        return;
    }
    Q_EMIT clockChanged(); // only the arcs moved: no row is made again
}

void NotificationCenter::step()
{
    const tn::Ms t = now();
    // Where each id's bead is now, before anything folds.
    QHash<uint, QVariantMap> beadOf;
    for (const QVariantMap &r : m_beads.rows()) {
        if (r.value(u"docking"_s).toBool()) {
            continue;
        }
        for (const QVariant &i : r.value(u"ids"_s).toList()) {
            beadOf[i.toUInt()] = r;
        }
    }
    const int dockMs = int((kFoldMs + kDockMs + kFadeMs) * m_motionScale);
    for (const tn::Event &ev : m_life.tick(t)) {
        if (ev.type == tn::Event::Expired) {
            // It stays in recall with its actions dimmed; a resident one's
            // actions stay live (the app keeps it, as in Plasma).
            if (m_data.contains(ev.id) && !m_data.value(ev.id).value(u"resident"_s).toBool()) {
                m_data[ev.id][u"expired"_s] = true;
                Q_EMIT expireRequested(ev.id);
                note(u"expired:%1"_s.arg(ev.id));
            }
            continue;
        }
        if (ev.type == tn::Event::Woke) {
            Q_EMIT arrived(ev.id);
            continue;
        }
        if (ev.type != tn::Event::Folded) {
            continue;
        }
        const QVariantMap bead = beadOf.value(ev.id);
        const QString key = bead.value(u"key"_s).toString();
        bool joined = false;
        for (Docking &d : m_docking) {
            if (!key.isEmpty() && d.key == key) {
                d.ids << ev.id;
                joined = true;
            }
        }
        if (!joined) {
            const QString k = key.isEmpty() ? u"d%1"_s.arg(++m_keySerial) : key;
            m_docking.append({ev.id, {ev.id}, k, QPointF(bead.value(u"cx"_s).toReal(), bead.value(u"cy"_s).toReal()), t + dockMs});
            // The bead's key goes with it to the recall button; the next one
            // from that app gets a bead of its own.
            const QString app = beadGroup(ev.id);
            if (m_beadKeys.value(app) == k) {
                m_beadKeys.remove(app);
            }
        }
        Q_EMIT folded(ev.id);
    }
    m_docking.erase(std::remove_if(m_docking.begin(), m_docking.end(),
                                   [t](const Docking &d) {
                                       return d.until <= t;
                                   }),
                    m_docking.end());
    rebuild();
    Q_EMIT clockChanged();
    schedule();
}

// ---- From the source ---------------------------------------------------------

tn::Incoming NotificationCenter::incoming(const QVariantMap &n) const
{
    tn::Incoming in;
    in.id = n.value(u"id"_s).toUInt();
    QString app = n.value(u"app"_s).toString();
    if (app.isEmpty()) {
        app = n.value(u"appName"_s).toString();
    }
    in.app = app.toStdString();
    in.kind = kindFromString(n.value(u"kind"_s).toString());
    in.persistent = n.value(u"persistent"_s).toBool();
    in.critical = n.value(u"critical"_s).toBool();
    in.expireAfter = n.value(u"expireTimeout"_s).toLongLong();
    return in;
}

void NotificationCenter::add(const QVariantMap &n)
{
    const uint id = n.value(u"id"_s).toUInt();
    QVariantMap data = n;
    if (data.value(u"app"_s).toString().isEmpty()) {
        data[u"app"_s] = n.value(u"appName"_s);
    }
    if (!data.contains(u"created"_s)) {
        data[u"created"_s] = QDateTime::currentMSecsSinceEpoch();
    }
    m_data[id] = data;
    const bool showing = m_life.add(incoming(data), now()) == tn::Phase::Showing;
    settle();
    if (showing && phase(id) == u"showing"_s) {
        Q_EMIT arrived(id);
    }
}

QByteArray NotificationCenter::recallSnapshotJson() const
{
    QJsonArray out;
    std::vector<uint> ids = m_life.recallList(); // newest first
    for (auto it = ids.rbegin(); it != ids.rend(); ++it) {
        if (m_data.contains(*it)) {
            QVariantMap d = m_data.value(*it);
            d[u"id"_s] = *it;
            if (d.value(u"image"_s).toString().startsWith(u"image://"_s)) {
                d.remove(u"image"_s); // held in this process only
            }
            out.append(QJsonObject::fromVariantMap(d));
        }
    }
    // Snoozed ones too, with the wall-clock time they come back (NT-12).
    for (auto it = m_snoozeWall.cbegin(); it != m_snoozeWall.cend(); ++it) {
        if (m_life.snoozedUntil(it.key()) > 0 && m_data.contains(it.key())) {
            QVariantMap d = m_data.value(it.key());
            d[u"id"_s] = it.key();
            d[u"snoozeWall"_s] = it.value();
            out.append(QJsonObject::fromVariantMap(d));
        }
    }
    return QJsonDocument(out).toJson(QJsonDocument::Compact);
}

void NotificationCenter::restoreRecallJson(const QByteArray &json)
{
    const QJsonArray list = QJsonDocument::fromJson(json).array();
    // Their own range: the server's ids start at 1 and the jobs' at
    // 0x40000000 (notificationsource.cpp), so a restored one meets neither.
    constexpr uint restoredBase = 0x60000000u;
    uint next = restoredBase + m_restored;
    for (const QJsonValue &v : list) {
        QVariantMap d = v.toObject().toVariantMap();
        if (d.isEmpty()) {
            continue;
        }
        const uint id = next++;
        const qint64 wakeAt = d.take(u"snoozeWall"_s).toLongLong();
        d[u"id"_s] = id;
        d[u"expired"_s] = true; // its app is not waiting for an answer any more
        m_data[id] = d;
        m_life.addDocked(incoming(d), now());
        if (wakeAt > 0) {
            // Still snoozed: it comes back when it was due (now, if that
            // time passed while the server was down).
            m_snoozeWall[id] = wakeAt;
            m_life.snooze(id, now() + std::max<qint64>(0, wakeAt - wallNow()), now());
        }
    }
    m_restored = next - restoredBase;
    rebuild();
    schedule();
}

void NotificationCenter::update(const QVariantMap &n)
{
    const uint id = n.value(u"id"_s).toUInt();
    if (!m_data.contains(id)) {
        add(n);
        return;
    }
    // Already on screen: the app only updated it (a player's next song, a
    // chat's typing line). It shows the new text with a fresh arc, but does
    // not chime again (NT-05). Out of sight (in recall or snoozed) and back
    // as a pill, it arrives.
    const bool wasShowing = phase(id) == u"showing"_s;
    const auto said = saidBy(id);
    QVariantMap &data = m_data[id];
    for (auto it = n.cbegin(); it != n.cend(); ++it) {
        data[it.key()] = it.value();
    }
    data.remove(u"expired"_s); // a replacement is live again
    dropDocking(id); // back on screen: not still flying to the button (NT-13)
    m_life.replace(incoming(data), now());
    settle();
    if (!wasShowing && phase(id) == u"showing"_s) {
        Q_EMIT arrived(id);
    }
    Q_EMIT clockChanged(); // the arc is full from now on, not from the next tick
    const auto says = saidBy(id);
    for (auto it = says.cbegin(); it != says.cend(); ++it) {
        const auto was = said.constFind(it.key());
        if (was != said.cend() && was->words != it->words) {
            Q_EMIT rewritten(it.key(), was->arc);
        }
    }
}

void NotificationCenter::setFields(uint id, const QVariantMap &fields)
{
    if (!m_data.contains(id)) {
        return;
    }
    QVariantMap &data = m_data[id];
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        data[it.key()] = it.value();
    }
    rebuild();
}

void NotificationCenter::dropDocking(uint id)
{
    for (Docking &d : m_docking) {
        d.ids.removeAll(id);
    }
    m_docking.erase(std::remove_if(m_docking.begin(), m_docking.end(),
                                   [](const Docking &d) {
                                       return d.ids.isEmpty();
                                   }),
                    m_docking.end());
    for (Docking &d : m_docking) {
        if (d.id == id) {
            d.id = d.ids.front();
        }
    }
}

void NotificationCenter::remove(uint id)
{
    if (!m_data.contains(id)) {
        return;
    }
    m_life.remove(id);
    m_data.remove(id);
    m_pushed.remove(id);
    dropDocking(id);
    rebuild();
    schedule();
}

void NotificationCenter::setProgress(uint id, qreal progress, bool running)
{
    m_life.setProgress(id, progress, running);
    rebuild();
}

// ---- From people -------------------------------------------------------------

void NotificationCenter::hold(uint id, bool held)
{
    m_life.hold(id, held, now());
    Q_EMIT clockChanged();
    schedule();
}

qreal NotificationCenter::fraction(uint id, qint64) const
{
    return m_life.fraction(id, now());
}

QVariantMap NotificationCenter::notification(uint id) const
{
    return m_data.contains(id) ? row(id, -1, false, {}) : QVariantMap{};
}

bool NotificationCenter::silent(uint id) const
{
    return m_data.value(id).value(u"silent"_s).toBool();
}

QString NotificationCenter::phase(uint id) const
{
    const tn::Entry *e = m_life.find(id);
    return e ? QString::fromLatin1(tn::phaseName(e->phase)) : QString();
}

bool NotificationCenter::recallOpen() const
{
    return m_life.recallOpen();
}

void NotificationCenter::setRecallOpen(bool open)
{
    if (open == recallOpen()) {
        return;
    }
    m_life.setRecallOpen(open, now());
    if (open) {
        m_leave.stop();
        m_leaving.clear(); // opened again while the old rows were leaving
    }
    // The next list is another one: nothing in it is pushed.
    m_recallWasOpen = false;
    m_recallBefore.clear();
    m_pushed.clear();
    m_fresh.clear();
    m_slide.stop();
    const bool sliding = recallSliding();
    m_slideRows = 0;
    m_gapSliding = false;
    m_bandHeld = QRectF();
    m_fadingRows.clear();
    if (sliding) {
        Q_EMIT recallSlidingChanged();
    }
    m_recallOffset = 0; // opens on the newest
    applyMetrics(); // recall's zoom applies while it is open only
    Q_EMIT anchorChanged();
    note(open ? u"recall-open"_s : u"recall-close"_s);
    rebuild();
    schedule();
}

void NotificationCenter::toggleRecall()
{
    setRecallOpen(!recallOpen());
}

int NotificationCenter::waitingCount() const
{
    int docking = 0;
    for (const Docking &d : m_docking) {
        docking += int(d.ids.size());
    }
    // A bead counts once it has landed on the button.
    return std::max(0, int(m_life.waitingCount()) - docking);
}

QString NotificationCenter::notificationMenu(uint id) const
{
    const QVariantMap n = m_data.value(id);
    tn::NotificationMenuInput in;
    in.id = id;
    const QString title = n.value(u"title"_s).toString();
    const QString name = n.value(u"appName"_s).toString();
    in.sender = (title.isEmpty() ? name : title).toStdString();
    in.app = name.toStdString();
    for (const QVariant &a : n.value(u"actions"_s).toList()) {
        const QVariantMap m = a.toMap();
        in.actions.push_back({m.value(u"key"_s).toString().toStdString(), m.value(u"label"_s).toString().toStdString()});
    }
    in.hasReply = n.value(u"hasReply"_s).toBool();
    in.replyLabel = n.value(u"replyLabel"_s).toString().toStdString();
    // Open: the app's default action while it is live, else starting the app
    // (or opening a download's result) when the host can.
    in.hasOpen = (n.value(u"hasDefault"_s).toBool() && !n.value(u"expired"_s).toBool()) || n.value(u"launchable"_s).toBool();
    in.configurable = n.value(u"configurable"_s, true).toBool();
    in.expired = n.value(u"expired"_s).toBool();
    for (const QString &e : m_layoutEntries) {
        in.layout.push_back(e.toStdString());
    }
    std::string menu = tn::notificationMenu(in);
#ifdef TICKTOCK_NOTIFICATIONS_PIE_LAYOUTS
    // The person's order for the fan forms (ticktockrc [Layouts]
    // notification@fan and @corner); the engine applies it as it opens.
    if (auto read = ticktock::pieengine::readMenu(menu); read.menu) {
        ticktock::pieengine::applyPieLayouts(*read.menu, "notification");
        menu = ticktock::pieengine::writeMenu(*read.menu, false);
    }
#endif
    return QString::fromStdString(menu);
}

QString NotificationCenter::historyMenu() const
{
    std::vector<tn::HistoryApp> apps;
    for (const auto &[app, ids] : m_life.byApp()) {
        tn::HistoryApp a;
        a.app = app;
        if (!ids.empty()) {
            a.label = m_data.value(ids.front()).value(u"appName"_s).toString().toStdString();
            a.icon = m_data.value(ids.front()).value(u"appIcon"_s).toString().toStdString();
        }
        for (tn::Id id : ids) {
            const QVariantMap n = m_data.value(id);
            a.notifications.emplace_back(id, n.value(u"title"_s).toString().toStdString());
            const bool openable = (n.value(u"hasDefault"_s).toBool() && !n.value(u"expired"_s).toBool()) || n.value(u"launchable"_s).toBool();
            if (!openable) {
                a.notOpenable.push_back(id);
            }
        }
        apps.push_back(a);
    }
    return QString::fromStdString(tn::historyMenu(apps));
}

void NotificationCenter::choose(const QString &type, const QVariantMap &args)
{
    const uint id = args.value(u"id"_s).toUInt();
    if (type == u"notification.copy"_s) {
        const QVariantMap n = m_data.value(id);
        Q_EMIT copyRequested(n.value(u"title"_s).toString() + u'\n' + n.value(u"text"_s).toString());
        note(u"copy:%1"_s.arg(id));
    } else if (type == u"notification.settings"_s) {
        Q_EMIT configureRequested(id);
        note(u"settings:%1"_s.arg(id));
    } else if (type == u"notification.action"_s) {
        invoke(id, args.value(u"key"_s).toString());
    } else if (type == u"notification.open"_s || type == u"history.open"_s) {
        open(id);
    } else if (type == u"notification.reply"_s) {
        Q_EMIT replyFieldRequested(id);
        note(u"reply-field:%1"_s.arg(id));
    } else if (type == u"notification.snooze"_s) {
        snooze(id, args.value(u"choice"_s).toString());
    } else if (type == u"notification.mute"_s) {
        muteApp(id);
    } else if (type == u"notification.dismiss"_s) {
        dismiss(id);
    }
}

void NotificationCenter::open(uint id)
{
    const QVariantMap n = m_data.value(id);
    if (!n.value(u"hasDefault"_s).toBool() || n.value(u"expired"_s).toBool()) {
        // No live default action: start the app from its desktop entry (a
        // download opens what it made). GUESS (open point): Plasma does
        // nothing here; rule 6.5 has Open bring up the app.
        Q_EMIT launchRequested(id);
        note(u"launch:%1"_s.arg(id));
        return;
    }
    Q_EMIT actionRequested(id, u"default"_s);
    note(u"open:%1"_s.arg(id));
}

void NotificationCenter::invoke(uint id, const QString &key)
{
    Q_EMIT actionRequested(id, key);
    note(u"action:%1:%2"_s.arg(id).arg(key));
}

void NotificationCenter::reply(uint id, const QString &text)
{
    Q_EMIT replyRequested(id, text);
    note(u"reply:%1:%2"_s.arg(id).arg(text));
}

void NotificationCenter::dismiss(uint id)
{
    Q_EMIT closeRequested(id);
    note(u"dismiss:%1"_s.arg(id));
    remove(id);
}

void NotificationCenter::snooze(uint id, const QString &choice)
{
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(wallNow());
    qint64 delta = 0;
    if (choice == u"10min"_s) {
        delta = 10 * 60 * 1000;
    } else if (choice == u"1hour"_s) {
        delta = 60 * 60 * 1000;
    } else if (choice == u"tonight"_s) {
        // GUESS: Tonight is 19:00 today; already evening, three hours on.
        const QDateTime evening(t.date(), QTime(19, 0));
        delta = t.time() < QTime(18, 0) ? t.msecsTo(evening) : 3 * 60 * 60 * 1000;
    } else if (choice == u"tomorrow"_s) {
        // GUESS: Tomorrow is 9:00 the next day.
        delta = t.msecsTo(QDateTime(t.date().addDays(1), QTime(9, 0)));
    } else {
        return;
    }
    dropDocking(id); // out of sight: not still flying to the button (NT-13)
    m_snoozeWall[id] = wallNow() + delta; // the wall clock decides (NT-04)
    m_life.snooze(id, now() + delta, now());
    note(u"snooze:%1:%2"_s.arg(id).arg(choice));
    rebuild();
    schedule();
}

void NotificationCenter::muteApp(uint id)
{
    const QString app = m_data.value(id).value(u"app"_s).toString();
    if (app.isEmpty()) {
        return;
    }
    if (!m_muted.contains(app)) {
        m_muted << app;
        m_life.setMuted(app.toStdString(), true);
        Q_EMIT settingsChanged();
        Q_EMIT muteChanged(app, true);
    }
    note(u"mute:%1"_s.arg(app));
}

void NotificationCenter::clearAll()
{
    m_clearingAll = true; // not one row at a time (closeGap)
    for (tn::Id id : m_life.recallList()) {
        Q_EMIT closeRequested(id);
        m_life.remove(id);
        m_data.remove(id);
    }
    m_docking.clear();
    note(u"clear-all"_s);
    rebuild();
    m_clearingAll = false;
    schedule();
}

void NotificationCenter::clearRecall(int atMostMs)
{
    if (!recallOpen()) {
        return;
    }
    slideDone(); // no row past the far edge is left to leave
    QList<QVariantMap> rows = atMostMs > 0 ? m_recall.rows() : QList<QVariantMap>();
    for (int i = 0; i < rows.size(); ++i) {
        // The oldest shown goes first and the newest last: the list draws
        // back toward the button (the watch's recall, motion guesses).
        rows[i][u"leaving"_s] = int(rows.size()) - 1 - i;
    }
    // Before they are cleared: the same rows stay in the model (and their
    // delegates), at recall's zoom, until they have left.
    m_leaving = rows;
    if (!rows.isEmpty()) {
        m_leave.start(atMostMs);
    }
    clearAll();
    setRecallOpen(false);
}

void NotificationCenter::leavingDone()
{
    if (!clearing()) {
        return;
    }
    m_leave.stop();
    m_leaving.clear();
    applyMetrics();
    Q_EMIT anchorChanged();
    applyFit();
}

QVariantList NotificationCenter::quickReplies(uint id) const
{
    const QVariantMap n = m_data.value(id);
    QVariantList out;
    if (n.value(u"expired"_s).toBool()) {
        return out;
    }
    if (n.value(u"hasReply"_s).toBool()) {
        const QString label = n.value(u"replyLabel"_s).toString();
        out << QVariantMap{{u"key"_s, u"reply"_s}, {u"label"_s, label.isEmpty() ? u"Reply"_s : label}};
    }
    for (const QVariant &a : n.value(u"actions"_s).toList()) {
        if (out.size() >= 3) {
            break;
        }
        out << a;
    }
    return out;
}

void NotificationCenter::note(const QString &action)
{
    m_lastAction = action;
    Q_EMIT lastActionChanged();
}

QString NotificationCenter::describe() const
{
    QStringList parts;
    std::vector<tn::Id> ids = m_life.recallList();
    for (tn::Id id : m_life.all()) {
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id); // snoozed ones last
        }
    }
    for (tn::Id id : ids) {
        const tn::Entry *e = m_life.find(id);
        parts << u"%1:%2:%3"_s.arg(id).arg(QString::fromStdString(e->app), QString::fromLatin1(tn::phaseName(e->phase)));
    }
    return parts.join(u'|');
}
