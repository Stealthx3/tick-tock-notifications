// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Milestone M0 placeholder for the org.ticktock.notifications QML module: it only reports the
// core version, which shows the renderer-to-core direction. No UI yet.

#pragma once

#include <QObject>
#include <QString>
#include <qqmlregistration.h>

class ModuleInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString coreVersion READ coreVersion CONSTANT)
    /// The water's shader was compiled in (Qt Shader Tools at build time).
    Q_PROPERTY(bool shaders READ shaders CONSTANT)

public:
    using QObject::QObject;
    QString coreVersion() const;
    bool shaders() const;
};
