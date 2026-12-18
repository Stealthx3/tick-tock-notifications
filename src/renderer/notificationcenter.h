// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer's view of the core: notifications in (from the host, which
// reads libnotificationmanager, or from tests), beads and pills out, and what
// people chose sent back to the host as signals. NotificationLayer.qml draws
// it. No Plasma here: the host does the D-Bus side.
//
// A notification is a map: id, app (the key: desktop entry or name), appName,
// title, text (plain, one line), body (rich text, for the expanded pill),
// kind ("plain", "reminder", "download", "call"), persistent, actions
// ([{key, label}]), hasReply, replyLabel, replyPlaceholder, replySubmit,
// hasDefault, configurable, expired, image (a URL), created (ms since the
// epoch), eventTime (ms since the epoch, reminders).

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QTimer>
#include <QVariantMap>
#include <qqmlregistration.h>

#include "appcolors.h"
#include "keyedlistmodel.h"
#include <lifecycle.h>
#include <listgeometry.h>

class NotificationCenter : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // ---- Settings -----------------------------------------------------------
    /// The hide delay in ms for every app, or -1 for Until dismissed (shell
    /// settings list). The host reads it from settings.
    Q_PROPERTY(int hideDelay READ hideDelay WRITE setHideDelay NOTIFY settingsChanged)
    /// Per-app overrides: {app: ms or -1}.
    Q_PROPERTY(QVariantMap appHideDelays READ appHideDelays WRITE setAppHideDelays NOTIFY settingsChanged)
    Q_PROPERTY(QStringList mutedApps READ mutedApps WRITE setMutedApps NOTIFY settingsChanged)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY settingsChanged)
    /// Effects speed: 1 is the default half-speed look; 0 turns animation off.
    /// The person's arrangement of the notification pie (ticktockrc
    /// [Layouts] notification); empty: the default. Used from the next summon.
    Q_PROPERTY(QStringList notificationLayout READ notificationLayout WRITE setNotificationLayout NOTIFY settingsChanged)
    Q_PROPERTY(qreal motionScale READ motionScale WRITE setMotionScale NOTIFY settingsChanged)

    // ---- Where The Timepiece is (the host reads its D-Bus object) -----------
    Q_PROPERTY(QString edge READ edge WRITE setEdge NOTIFY anchorChanged)
    Q_PROPERTY(QRectF footprint READ footprint WRITE setFootprint NOTIFY anchorChanged)
    Q_PROPERTY(QRectF clockRect READ clockRect WRITE setClockRect NOTIFY anchorChanged)
    Q_PROPERTY(QRectF recallRect READ recallRect WRITE setRecallRect NOTIFY anchorChanged)
    Q_PROPERTY(QPointF dockPoint READ dockPoint NOTIFY anchorChanged)
    /// -1: pills open to the left of their beads; +1: to the right.
    Q_PROPERTY(int pillSide READ pillSide NOTIFY anchorChanged)
    /// +1: an expanding pill grows down; -1: up (away from the edge).
    Q_PROPERTY(int pillGrowth READ pillGrowth NOTIFY anchorChanged)
    /// The first angle of a fan opening off The Timepiece's edge (the history pie).
    Q_PROPERTY(qreal fanStart READ fanStart NOTIFY anchorChanged)

    // ---- What to draw -------------------------------------------------------
    /// One row per bead showing, and per bead docking: key, ids, count, id
    /// (the pill shown), app, appName, appIcon (an icon name), letter, color, title, text, body, time,
    /// kind, progress, running, docking, cx, cy (the bead's center), expired,
    /// actions, hasReply, replyLabel, replyPlaceholder, replySubmit,
    /// hasDefault, image.
    Q_PROPERTY(KeyedListModel *beads READ beads CONSTANT)
    /// The recall list, newest first: the same rows, one per notification.
    /// `fresh`: it came in while the list was open. `pushed`: a point that
    /// changes when a newcomer moves the row, or a row that leaves the open
    /// list (dismissed, closed by its app, snoozed) leaves a gap it closes;
    /// x a serial number and y how far it moved down the screen, in pixels
    /// (scrolling, the zoom, The Timepiece and Clear all never change it).
    /// `gone`: it has left the open list and is drawn where it was while it
    /// fades, until the slide is over.
    Q_PROPERTY(KeyedListModel *recall READ recall CONSTANT)
    Q_PROPERTY(bool recallOpen READ recallOpen WRITE setRecallOpen NOTIFY changed)
    /// The surface's size. With it, the beads showing are capped at the rows
    /// that fit, and recall scrolls (maintainer's decision, 2026-12-01).
    /// Empty: no cap, no scrolling.
    Q_PROPERTY(QSizeF screenSize READ screenSize WRITE setScreenSize NOTIFY anchorChanged)
    /// Recall is one continuous list (maintainer's decision on open point 26,
    /// 2026-12-01). This many rows show whole; where the list goes on, the
    /// next row shows cut off at the band's far edge, and the "N more" count
    /// stays on screen past it.
    Q_PROPERTY(int recallFit READ recallFit NOTIFY anchorChanged)
    /// How far recall has scrolled, in pixels toward the older end (0: the
    /// newest sits on the button). Clamped so the oldest stops at the last
    /// whole row.
    Q_PROPERTY(qreal recallOffset READ recallOffset WRITE setRecallOffset NOTIFY changed)
    /// The offset in whole rows (tests).
    Q_PROPERTY(int recallScroll READ recallScroll NOTIFY changed)
    /// The older rows past the far end, not wholly shown: the "N more" count.
    Q_PROPERTY(int recallOlder READ recallOlder NOTIFY changed)
    /// Where recall's rows show (full width; rows are cut at its edges); the
    /// row of Clear all and Do not disturb, the nearest to the recall button,
    /// which no row ever enters; and the "N more" count past the far edge.
    /// The buttons' row depends on The Timepiece and the zoom only, never on
    /// the list (maintainer, 2026-12-16).
    Q_PROPERTY(QRectF recallBand READ recallBand NOTIFY changed)
    Q_PROPERTY(QPointF recallControlsAt READ recallControlsAt NOTIFY changed)
    Q_PROPERTY(QPointF recallMoreAt READ recallMoreAt NOTIFY changed)
    /// Clear all was pressed: its rows are gone, and still drawn while they
    /// leave for the recall button.
    Q_PROPERTY(bool clearing READ clearing NOTIFY changed)
    /// How long the open list's rows take to make room for a newcomer, or to
    /// close a gap and fade the row that left (the layer sets it; 0: at once, no
    /// animation). Meanwhile the rows a newcomer pushes past the far edge stay
    /// in `recall`, with `cut` 1, and a gap's `recallBand` keeps its old reach
    /// too.
    Q_PROPERTY(int recallSlideMs READ recallSlideMs WRITE setRecallSlideMs NOTIFY recallSlideMsChanged)
    /// Rows are making room, or closing a gap, now.
    Q_PROPERTY(bool recallSliding READ recallSliding NOTIFY recallSlidingChanged)
    /// One row's step along the list, in pixels (scrolling by rows).
    Q_PROPERTY(qreal rowStep READ rowStep NOTIFY anchorChanged)
    /// How many are waiting on the recall button (rule 6.3).
    Q_PROPERTY(int waitingCount READ waitingCount NOTIFY changed)
    /// Steady milliseconds; ticks while an arc runs, for the arcs to redraw.
    Q_PROPERTY(qint64 clock READ clock NOTIFY clockChanged)
    /// Something else in the layer draws steadily (the water in a transfer's
    /// bead) and calls frame() each time: the arcs go by that, not by a timer
    /// of their own, so the surface is drawn once for both.
    Q_PROPERTY(bool steppedOutside READ steppedOutside WRITE setSteppedOutside NOTIFY steppedOutsideChanged)
    /// The last thing chosen, for tests: "dismiss:3", "action:3:yes", ...
    Q_PROPERTY(QString lastAction READ lastAction NOTIFY lastActionChanged)

    // Sizes for this screen (core listMetrics).
    /// What text and details are multiplied by, from The Timepiece's clock.
    Q_PROPERTY(qreal uiScale READ uiScale NOTIFY anchorChanged)
    /// Recall's own zoom (rule 1.15; the host's remembered `recall`), 0.5
    /// to 3: its rows, pills, text and buttons, only while recall is open.
    Q_PROPERTY(qreal recallZoom READ recallZoom WRITE setRecallZoom NOTIFY anchorChanged)
    /// The zoom in use: recallZoom while recall is open, otherwise 1.
    Q_PROPERTY(qreal zoom READ zoom NOTIFY anchorChanged)
    Q_PROPERTY(qreal beadSize READ beadSize NOTIFY anchorChanged)
    Q_PROPERTY(qreal pillLength READ pillLength NOTIFY anchorChanged)
    Q_PROPERTY(qreal pillThickness READ pillThickness NOTIFY anchorChanged)

public:
    explicit NotificationCenter(QObject *parent = nullptr);

    int hideDelay() const;
    void setHideDelay(int ms);
    QVariantMap appHideDelays() const { return m_appDelays; }
    void setAppHideDelays(const QVariantMap &delays);
    QStringList mutedApps() const { return m_muted; }
    void setMutedApps(const QStringList &apps);
    bool doNotDisturb() const;
    void setDoNotDisturb(bool on);
    QStringList notificationLayout() const { return m_layoutEntries; }
    void setNotificationLayout(const QStringList &entries);
    qreal motionScale() const { return m_motionScale; }
    void setMotionScale(qreal s);

    QString edge() const;
    void setEdge(const QString &edge);
    QRectF footprint() const;
    void setFootprint(const QRectF &r);
    QRectF clockRect() const;
    void setClockRect(const QRectF &r);
    QRectF recallRect() const;
    void setRecallRect(const QRectF &r);
    QPointF dockPoint() const;
    int pillSide() const;
    int pillGrowth() const;
    qreal fanStart() const;
    /// Uses the fallback anchor (bottom center) for a screen of this size.
    Q_INVOKABLE void useFallbackAnchor(qreal screenWidth, qreal screenHeight);
    /// Where The Timepiece is, all at once: one anchorChanged and one
    /// layout, never a mix of the old place and the new.
    Q_INVOKABLE void setAnchor(const QString &edge, const QRectF &footprint, const QRectF &clock, const QRectF &recall);

    QSizeF screenSize() const { return m_screen; }
    void setScreenSize(const QSizeF &size);
    int recallFit() const;
    qreal recallOffset() const { return m_recallOffset; }
    void setRecallOffset(qreal offset);
    int recallScroll() const;
    int recallOlder() const { return m_recallMore; }
    QRectF recallBand() const { return m_recallBand; }
    QPointF recallControlsAt() const { return m_recallControls; }
    QPointF recallMoreAt() const { return m_recallMoreAt; }
    bool clearing() const { return !m_leaving.isEmpty(); }
    int recallSlideMs() const { return m_slideMs; }
    void setRecallSlideMs(int ms);
    bool recallSliding() const { return m_slideRows > 0 || m_gapSliding; }
    /// The latest `pushed` serial number.
    Q_INVOKABLE int pushSerial() const { return m_pushSerial; }
    /// Rows are being pushed in this very change of `recall`: one made now
    /// with the latest serial number comes from past the near edge. One made
    /// later was scrolled into view.
    Q_INVOKABLE bool pushingNow() const { return m_pushingNow; }
    qreal rowStep() const { return m_metrics.row; }
    /// Scrolls recall by `rows`: positive toward the older end.
    Q_INVOKABLE void scrollRecall(int rows);
    /// Scrolls recall by `pixels`: positive toward the older end.
    Q_INVOKABLE void scrollRecallBy(qreal pixels);

    KeyedListModel *beads() { return &m_beads; }
    KeyedListModel *recall() { return &m_recall; }
    bool recallOpen() const;
    void setRecallOpen(bool open);
    int waitingCount() const;
    qint64 clock() const;
    bool steppedOutside() const { return m_steppedOutside; }
    void setSteppedOutside(bool on);
    /// One step of the arcs: nothing while none runs down and no bead docks.
    Q_INVOKABLE void frame();
    QString lastAction() const { return m_lastAction; }
    qreal recallZoom() const { return m_recallZoom; }
    void setRecallZoom(qreal zoom);
    qreal zoom() const { return m_zoom; }
    qreal uiScale() const { return m_metrics.scale; }
    qreal beadSize() const { return m_metrics.bead; }
    qreal pillLength() const { return m_metrics.pillLength; }
    qreal pillThickness() const { return m_metrics.pillThickness; }

    // ---- From the source (host or test) ------------------------------------
    Q_INVOKABLE void add(const QVariantMap &notification);
    /// Replaced by the app (same id): it arrives again.
    Q_INVOKABLE void update(const QVariantMap &notification);
    Q_INVOKABLE void remove(uint id);
    /// Download progress, 0 to 1.
    Q_INVOKABLE void setProgress(uint id, qreal progress, bool running);
    /// Changes what a notification says without making it arrive again.
    Q_INVOKABLE void setFields(uint id, const QVariantMap &fields);

    // ---- From people (QML) --------------------------------------------------
    Q_INVOKABLE void hold(uint id, bool held);
    Q_INVOKABLE qreal fraction(uint id, qint64 clock) const;
    Q_INVOKABLE QVariantMap notification(uint id) const;
    Q_INVOKABLE QString phase(uint id) const;
    /// The app asked for no sound (suppress-sound): no theme sound for it.
    Q_INVOKABLE bool silent(uint id) const;
    Q_INVOKABLE void toggleRecall();
    Q_INVOKABLE QString notificationMenu(uint id) const;
    Q_INVOKABLE QString historyMenu() const;
    /// A pie's choice: its action type and args (menus.h).
    Q_INVOKABLE void choose(const QString &actionType, const QVariantMap &args);
    Q_INVOKABLE void open(uint id);
    Q_INVOKABLE void invoke(uint id, const QString &key);
    Q_INVOKABLE void reply(uint id, const QString &text);
    Q_INVOKABLE void dismiss(uint id);
    Q_INVOKABLE void snooze(uint id, const QString &choice);
    Q_INVOKABLE void muteApp(uint id);
    Q_INVOKABLE void clearAll();
    /// Clear all from the open list: everything is cleared and recall closes
    /// at once, and its rows stay in the model to be drawn leaving
    /// (`leaving`: 0 goes first, the newest last), until leavingDone(), or
    /// `atMostMs` at the latest.
    Q_INVOKABLE void clearRecall(int atMostMs);
    Q_INVOKABLE void leavingDone();
    /// The recall list as JSON, oldest first, for the host to keep across a
    /// crash; restoreRecall() puts it back (docked, actions dimmed, under new
    /// ids from 0x60000000, which meet neither the server's nor the jobs').
    Q_INVOKABLE QByteArray recallSnapshotJson() const;
    Q_INVOKABLE void restoreRecallJson(const QByteArray &json);
    /// Up to three quick replies (rule 6.4): Reply first when the app has
    /// it, then the app's actions in its order. [{key, label}], key "reply"
    /// for Reply.
    Q_INVOKABLE QVariantList quickReplies(uint id) const;

    /// Tests: a manual clock. From the first call, time moves only here.
    Q_INVOKABLE void advance(int ms);
    /// Tests: the wall clock (ms since the epoch) snoozes are set against;
    /// from the first call it moves only here. A wall clock that runs on
    /// while the monotonic one stands still is a suspend.
    Q_INVOKABLE void setWallClock(qint64 msSinceEpoch);
    /// Tests: the 50 ms redraw timer runs (only while an arc runs down and
    /// nothing outside steps it).
    Q_INVOKABLE bool ticking() const { return m_ticker.isActive(); }
    /// Re-reads the wall clock for every snooze: one whose wall-clock time
    /// came during a suspend wakes now. Run every 30 s, and by tests.
    Q_INVOKABLE void rebaseSnoozes();
    /// Describes the state for tests: "id:app:phase" per notification,
    /// newest first, joined by "|".
    Q_INVOKABLE QString describe() const;

Q_SIGNALS:
    void settingsChanged();
    void anchorChanged();
    void changed();
    void clockChanged();
    void steppedOutsideChanged();
    void lastActionChanged();
    void recallSlideMsChanged();
    void recallSlidingChanged();
    // To the host.
    void closeRequested(uint id);
    void actionRequested(uint id, const QString &key);
    /// Open with no live default action: start the app (or, for a download,
    /// open what it made).
    void launchRequested(uint id);
    /// The app's own timeout ended: the host tells the server (expired).
    void expireRequested(uint id);
    void replyRequested(uint id, const QString &text);
    void configureRequested(uint id);
    void copyRequested(const QString &text);
    void muteChanged(const QString &app, bool muted);
    void doNotDisturbChanged(bool on);
    // To QML.
    void replyFieldRequested(uint id);
    void folded(uint id);
    /// Its app replaced it, and the row `key` (of beads or recall) says
    /// something else now: title, text or body. Its arc was at `arc` before.
    void rewritten(const QString &key, qreal arc);
    /// It arrived as a bead and pill: new, replaced by its app while out of
    /// sight, or back from a snooze (not one that went straight to recall,
    /// nor an update to one already showing). For its sound.
    void arrived(uint id);

private:
    using Ms = ticktock::notifications::Ms;
    Ms now() const;
    void step();
    /// Takes `id` out of the beads flying to the recall button.
    void dropDocking(uint id);
    void rebuild();
    void schedule();
    QVariantMap row(uint id, int slot, bool docking, const QPointF &at) const;
    ticktock::notifications::Incoming incoming(const QVariantMap &n) const;
    void note(const QString &action);
    ticktock::notifications::ListGeometry geometry() const;
    ticktock::notifications::RecallGeometry recallGeometry() const;
    void applyFit(); ///< the bead cap, from the screen and the anchor
    void applyMetrics(); ///< the sizes, from The Timepiece's clock
    bool m_fallbackAnchor = true;
    uint m_restored = 0; ///< ids handed to restored notifications so far
    qreal m_recallZoom = 1;
    qreal m_zoom = 1;
    /// add() and update(): fold what the cap pushes out at once.
    void settle();

    ticktock::notifications::Lifecycle m_life;
    ticktock::notifications::Anchor m_anchor = ticktock::notifications::fallbackAnchor(1280, 800);
    ticktock::notifications::ListMetrics m_metrics;
    ticktock::notifications::ListMetrics m_base; ///< m_metrics before recall's zoom
    QHash<uint, QVariantMap> m_data;
    QSizeF m_screen;
    mutable AppColors m_appColors; // sampled once per app, from row()
    qreal m_recallOffset = 0;
    int m_recallMore = 0;
    QRectF m_recallBand;
    QPointF m_recallControls;
    QPointF m_recallMoreAt;
    QList<QVariantMap> m_leaving; ///< Clear all: the rows as they stood, until m_leave
    QTimer m_leave;
    /// What the list's newcomers push, against the list as it was.
    void findPushed(const std::vector<ticktock::notifications::Id> &list, double step);
    /// What a dismissed row's gap moves, against the list as it was.
    void closeGap(const std::vector<ticktock::notifications::Id> &was, const std::vector<ticktock::notifications::Id> &list, double step, double scrolled,
                  const QRectF &bandWas, const QList<QVariantMap> &drawnWas);
    void slideDone();
    struct Said {
        QStringList words; ///< title, text and body
        qreal arc = 0;
    };
    /// What each row showing `id` says, by its key.
    QHash<QString, Said> saidBy(uint id) const;
    std::vector<ticktock::notifications::Id> m_recallBefore; ///< the open list, at the last rebuild
    bool m_recallWasOpen = false;
    QHash<uint, QPointF> m_pushed;
    QSet<uint> m_fresh; ///< this rebuild's newcomers
    int m_pushSerial = 0;
    bool m_pushingNow = false;
    int m_slideMs = 0;
    int m_slideRows = 0; ///< how many rows past the far edge are still drawn
    /// clearAll(): every row goes at once, not one at a time.
    bool m_clearingAll = false;
    /// Rows that left the open list, drawn where they were while they fade
    /// (`gone`), until the slide is over.
    QList<QVariantMap> m_fadingRows;
    /// A row's gap is closing: the band as it reached since it began.
    bool m_gapSliding = false;
    QRectF m_bandHeld;
    QTimer m_slide;
    qreal maxRecallOffset() const;
    struct Docking {
        uint id;
        QList<uint> ids;
        QString key;
        QPointF from;
        Ms until;
    };
    QList<Docking> m_docking;
    QHash<QString, QString> m_beadKeys; // beadGroup -> key of its bead showing now
    QString beadGroup(uint id) const;
    int m_keySerial = 0;
    QVariantMap m_appDelays;
    QStringList m_muted;
    QStringList m_layoutEntries;
    qreal m_motionScale = 1;
    KeyedListModel m_beads;
    KeyedListModel m_recall;
    QElapsedTimer m_elapsed;
    bool m_manualClock = false;
    Ms m_manual = 0;
    QTimer m_ticker; // redraws the arcs while one runs, unless stepped from outside
    bool m_steppedOutside = false;
    bool m_drawing = false; // an arc runs down or a bead docks
    QTimer m_minute; // refreshes "now" and the times, re-reads the wall clock
    QTimer m_wake; // single shot: the next snooze, timeout or fold while the ticker rests
    qint64 wallNow() const;
    QHash<uint, qint64> m_snoozeWall; ///< each snooze's end, ms since the epoch
    bool m_manualWall = false;
    qint64 m_wall = 0;
    QString m_lastAction;
};
