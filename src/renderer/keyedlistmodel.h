// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A list model whose rows are maps with a stable "key". setRows() moves,
// inserts, updates and removes rows to match a new list, so a QML delegate
// lives as long as its key does and its animations (the fold, the dock) are
// not cut short by a reset.

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QVariantMap>
#include <qqmlregistration.h>

class KeyedListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    /// `roles`: the map keys QML reads as roles ("key" is always one).
    explicit KeyedListModel(const QStringList &roles, QObject *parent = nullptr);

    void setRows(const QList<QVariantMap> &rows);
    const QList<QVariantMap> &rows() const { return m_rows; }
    int count() const { return int(m_rows.size()); }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void countChanged();

private:
    QStringList m_roles;
    QList<QVariantMap> m_rows;
};
