// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The notifications' layer-shell surface (main.cpp sets it up): transparent,
// covering its screen, with the beads, pills, recall list and pies drawn
// where they are.

import QtQuick
import org.ticktock.notifications

Window {
    id: win
    color: "transparent"
    flags: Qt.FramelessWindowHint
    visible: false

    property alias center: nc
    property alias layer: view

    NotificationCenter { id: nc }
    NotificationLayer {
        id: view
        anchors.fill: parent
        center: nc
        focus: true
    }
}
