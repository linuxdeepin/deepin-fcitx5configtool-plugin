// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef IMCONFIGOPERATION_H
#define IMCONFIGOPERATION_H

#include <QAbstractItemModel>
#include <QDBusPendingCallWatcher>
#include <QObject>

#include "immodel.h"
#include <fcitxqtdbustypes.h>

namespace deepin {
namespace fcitx5configtool {

class IMConfigModelInterface;
class IMProxyModel;
class FilteredIMModel;
class Fcitx5Connection;

class IMConfigOperation : public QObject {
    Q_OBJECT
    Q_PROPERTY(deepin::fcitx5configtool::FilteredIMModel *currentIMModel READ currentIMModel
                   CONSTANT)
    Q_PROPERTY(
        deepin::fcitx5configtool::IMProxyModel *availIMModel READ availIMModel CONSTANT)
    Q_PROPERTY(QString defaultLayout READ defaultLayout WRITE setDefaultLayout
                   NOTIFY defaultLayoutChanged)
    Q_PROPERTY(QStringList groups READ groups NOTIFY groupsChanged)
    Q_PROPERTY(QString currentGroup READ currentGroup WRITE setCurrentGroup)
    Q_PROPERTY(bool needSave READ needSave)
    Q_PROPERTY(bool needUpdate READ needUpdate NOTIFY needUpdateChanged)
public:
    IMConfigOperation(Fcitx5Connection *dbus, QObject *parent);
    ~IMConfigOperation();

    FilteredIMModel *currentIMModel() const { return currentIMModel_; }
    IMProxyModel *availIMModel() const { return availIMModel_; }
    const QStringList &groups() const { return groups_; }
    const QString &currentGroup() const { return lastGroup_; }
    void setCurrentGroup(const QString &name);
    bool needSave() const { return needSave_; }
    bool needUpdate() const { return needUpdate_; }

    void addIM(const QModelIndex &index);
    void addIMs(const QModelIndexList &indexes);
    void removeIM(const QModelIndex &index);

    const auto &imEntries() const { return imEntries_; }
    void setIMEntries(const fcitx::FcitxQtStringKeyValueList &imEntries) {
        imEntries_ = imEntries;
        updateIMList();
    }

    const QString &defaultLayout() const { return defaultLayout_; }
    void setDefaultLayout(const QString &l) {
        if (defaultLayout_ != l) {
            defaultLayout_ = l;
            emitChanged();
            Q_EMIT defaultLayoutChanged();
        }
    }

    Q_INVOKABLE void setLayout(const QString &im, const QString &layout) {
        for (auto &imEntry : imEntries_) {
            if (imEntry.key() == im) {
                imEntry.setValue(layout);
                emitChanged();
                updateIMList();
                return;
            }
        }
    }

    void emitChanged();

public Q_SLOTS:
    void addGroup(const QString &name);
    void deleteGroup(const QString &name);
    void save();
    void load();
    void defaults();
    void addIM(int index);
    void removeIM(int index);
    void move(int from, int to);
    void refresh();
    void restart();

Q_SIGNALS:
    void changed();
    void currentGroupChanged(const QString &group);
    void groupsChanged(const QStringList &groups);
    void imListChanged();
    void defaultLayoutChanged();
    void needUpdateChanged(bool);
    void saveFinished(bool success);

private Q_SLOTS:
    void availabilityChanged();
    void fetchGroupInfoFinished(QDBusPendingCallWatcher *watcher);
    void fetchInputMethodsFinished(QDBusPendingCallWatcher *watcher);
    void fetchGroupsFinished(QDBusPendingCallWatcher *watcher);
    void checkUpdateFinished(QDBusPendingCallWatcher *watcher);

private:
    void reloadGroup();
    void updateIMList(bool excludeCurrent = false);

    Fcitx5Connection *dbus_;
    IMProxyModel *availIMModel_;
    IMConfigModelInterface *internalAvailIMModel_ = nullptr;
    FilteredIMModel *currentIMModel_;
    QString defaultLayout_;
    fcitx::FcitxQtStringKeyValueList imEntries_;
    fcitx::FcitxQtInputMethodEntryList allIMs_;
    QStringList groups_;
    QString lastGroup_;
    bool needSave_ = false;
    bool needUpdate_ = false;
};

}   // namespace fcitx5configtool
}   // namespace deepin

#endif   // IMCONFIGOPERATION_H
