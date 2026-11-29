// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "keyedlistmodel.h"

#include <QSet>

using namespace Qt::StringLiterals;

KeyedListModel::KeyedListModel(const QStringList &roles, QObject *parent)
    : QAbstractListModel(parent)
    , m_roles(roles)
{
    if (!m_roles.contains(u"key"_s)) {
        m_roles.prepend(u"key"_s);
    }
}

void KeyedListModel::setRows(const QList<QVariantMap> &target)
{
    const int before = count();
    QSet<QString> keep;
    for (const QVariantMap &r : target) {
        keep.insert(r.value(u"key"_s).toString());
    }
    // Remove rows whose key is gone, from the end.
    for (int i = count() - 1; i >= 0; --i) {
        if (!keep.contains(m_rows[i].value(u"key"_s).toString())) {
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        }
    }
    // Then walk the target: move or insert each key into place, update it.
    for (int i = 0; i < target.size(); ++i) {
        const QString key = target[i].value(u"key"_s).toString();
        int at = -1;
        for (int j = i; j < count(); ++j) {
            if (m_rows[j].value(u"key"_s).toString() == key) {
                at = j;
                break;
            }
        }
        if (at < 0) {
            beginInsertRows({}, i, i);
            m_rows.insert(i, target[i]);
            endInsertRows();
            continue;
        }
        if (at != i) {
            beginMoveRows({}, at, at, {}, i);
            m_rows.move(at, i);
            endMoveRows();
        }
        if (m_rows[i] != target[i]) {
            QList<int> changed;
            for (int r = 0; r < m_roles.size(); ++r) {
                if (m_rows[i].value(m_roles[r]) != target[i].value(m_roles[r])) {
                    changed << Qt::UserRole + 1 + r;
                }
            }
            m_rows[i] = target[i];
            Q_EMIT dataChanged(index(i), index(i), changed);
        }
    }
    if (count() != before) {
        Q_EMIT countChanged();
    }
}

int KeyedListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant KeyedListModel::data(const QModelIndex &index, int role) const
{
    const int r = role - Qt::UserRole - 1;
    if (!index.isValid() || index.row() >= count() || r < 0 || r >= m_roles.size()) {
        return {};
    }
    return m_rows[index.row()].value(m_roles[r]);
}

QHash<int, QByteArray> KeyedListModel::roleNames() const
{
    QHash<int, QByteArray> names;
    for (int r = 0; r < m_roles.size(); ++r) {
        names[Qt::UserRole + 1 + r] = m_roles[r].toUtf8();
    }
    return names;
}

QVariantMap KeyedListModel::get(int row) const
{
    return row >= 0 && row < count() ? m_rows[row] : QVariantMap{};
}
