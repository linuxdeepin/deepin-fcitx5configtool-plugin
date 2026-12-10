// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "imconfigoperation.h"

#include "fcitx5connection.h"
#include "immodel.h"

#include <QLoggingCategory>
#include <QSet>

Q_LOGGING_CATEGORY(fcitx5IMConfig, "fcitx5.configtool.imconfig")

namespace deepin {
namespace fcitx5configtool {
using namespace fcitx;

IMConfigOperation::IMConfigOperation(Fcitx5Connection *dbus, QObject *parent)
    : QObject(parent), dbus_(dbus), availIMModel_(new IMProxyModel(this)),
      currentIMModel_(new FilteredIMModel(FilteredIMModel::CurrentIM, this)) {
    qCDebug(fcitx5IMConfig) << "Initializing IMConfigOperation";

    connect(dbus_, &Fcitx5Connection::availabilityChanged, this,
            &IMConfigOperation::availabilityChanged);
    availabilityChanged();

    auto flattenAvailIMModel =
        new FilteredIMModel(FilteredIMModel::AvailIM, this);
    availIMModel_->setSourceModel(flattenAvailIMModel);
    internalAvailIMModel_ = flattenAvailIMModel;

    connect(currentIMModel_, &FilteredIMModel::imListChanged, this,
            [this](const FcitxQtInputMethodEntryList &list) {
                auto old = imEntries_;

                // Build lookup from old entries (preserve values)
                QMap<QString, FcitxQtStringKeyValue> oldMap;
                for (const auto &entry : old) {
                    oldMap[entry.key()] = entry;
                }

                // Build set of keys in the model's current list
                QSet<QString> modelKeys;
                for (const auto &item : list) {
                    modelKeys.insert(item.uniqueName());
                }

                // Build set of all known IM unique names (from allIMs_)
                QSet<QString> allKnownIMs;
                for (const auto &im : allIMs_) {
                    allKnownIMs.insert(im.uniqueName());
                }

                // Merge: build the reordered list of known entries from the
                // model's order, then walk through old entries replacing known
                // entries in-place while preserving unknown entries at their
                // original relative positions.
                //
                // Example: old=[A, unknown, B], model=[B, A]
                // → reorderedKnown=[B, A], result=[B, unknown, A]
                FcitxQtStringKeyValueList reorderedKnown;
                for (const auto &modelItem : list) {
                    auto it = oldMap.find(modelItem.uniqueName());
                    if (it != oldMap.end()) {
                        reorderedKnown.push_back(it.value());
                    } else {
                        FcitxQtStringKeyValue kv;
                        kv.setKey(modelItem.uniqueName());
                        kv.setValue(QString());
                        reorderedKnown.push_back(kv);
                    }
                }

                FcitxQtStringKeyValueList newEntries;
                int knownIdx = 0;
                for (const auto &oldEntry : old) {
                    if (modelKeys.contains(oldEntry.key())) {
                        // Known entry — take next from reordered list
                        if (knownIdx < reorderedKnown.size()) {
                            newEntries.push_back(reorderedKnown[knownIdx]);
                            ++knownIdx;
                        }
                    } else if (!allKnownIMs.contains(oldEntry.key())) {
                        // Unknown entry — preserve at original position
                        newEntries.push_back(oldEntry);
                    }
                    // else: known IM removed by user — skip
                }

                // Append remaining new entries (additions not yet placed)
                while (knownIdx < reorderedKnown.size()) {
                    newEntries.push_back(reorderedKnown[knownIdx]);
                    ++knownIdx;
                }

                imEntries_ = newEntries;
                updateIMList(true);
                emitChanged();
            });
}

IMConfigOperation::~IMConfigOperation() {
    qCDebug(fcitx5IMConfig) << "Destroying IMConfigOperation";
}

void IMConfigOperation::save() {
    qCDebug(fcitx5IMConfig) << "Entering save";
    if (!dbus_->controller()) {
        qCWarning(fcitx5IMConfig) << "Cannot save - DBus controller not available";
        Q_EMIT saveFinished(false);
        return;
    }
    if (needSave_) {
        qCInfo(fcitx5IMConfig) << "Saving IM configuration for group:" << lastGroup_
                         << "with" << imEntries_.size() << "IM entries";
        auto call = dbus_->controller()->SetInputMethodGroupInfo(
            lastGroup_, defaultLayout_, imEntries_);
        auto watcher = new QDBusPendingCallWatcher(call, this);
        watcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this](QDBusPendingCallWatcher *watcher) {
                    watcher->deleteLater();
                    quint64 gen = watcher->property("generation").toULongLong();
                    if (gen != dbus_->generation()) {
                        qCWarning(fcitx5IMConfig) << "Ignoring stale save reply (generation mismatch)";
                        return;
                    }
                    if (watcher->isError()) {
                        qCWarning(fcitx5IMConfig) << "Failed to save IM config:" << watcher->error().message();
                        Q_EMIT saveFinished(false);
                        return;
                    }
                    qCInfo(fcitx5IMConfig) << "IM config saved successfully, reloading from server";
                    needSave_ = false;
                    setCurrentGroup(lastGroup_);
                    Q_EMIT saveFinished(true);
                });
    } else {
        qCDebug(fcitx5IMConfig) << "No changes to save";
        Q_EMIT saveFinished(true);
    }
}

void IMConfigOperation::load() {
    qCDebug(fcitx5IMConfig) << "Loading IM configuration";
    availabilityChanged();
}

void IMConfigOperation::defaults() {
    qCDebug(fcitx5IMConfig) << "Resetting IM config to defaults";
}

void IMConfigOperation::addIM(int idx) {
    qCDebug(fcitx5IMConfig) << "Entering addIM with index:" << idx;
    auto index = availIMModel_->index(idx, 0);
    addIM(index);
}

void IMConfigOperation::addIM(const QModelIndex &index) {
    qCDebug(fcitx5IMConfig) << "Entering addIM with model index";
    if (!index.isValid()) {
        qCWarning(fcitx5IMConfig) << "Attempted to add IM with invalid index";
        return;
    }
    auto uniqueName = index.data(FcitxIMUniqueNameRole).toString();
    qCInfo(fcitx5IMConfig) << "Adding IM:" << uniqueName;
    FcitxQtStringKeyValue imEntry;
    imEntry.setKey(uniqueName);
    imEntries_.push_back(imEntry);
    updateIMList();
    emitChanged();
}

void IMConfigOperation::addIMs(const QModelIndexList &indexes) {
    qCDebug(fcitx5IMConfig) << "Entering addIMs with" << indexes.count() << "indexes.";
    for (const auto &index : indexes) {
        if (!index.isValid()) {
            continue;
        }
        auto uniqueName = index.data(FcitxIMUniqueNameRole).toString();
        FcitxQtStringKeyValue imEntry;
        imEntry.setKey(uniqueName);
        imEntries_.push_back(imEntry);
    }
    updateIMList();
    emitChanged();
}

void IMConfigOperation::removeIM(int idx) {
    qCInfo(fcitx5IMConfig) << "Removing IM at index:" << idx;
    currentIMModel_->remove(idx);
}

void IMConfigOperation::removeIM(const QModelIndex &index) {
    qCInfo(fcitx5IMConfig) << "Removing IM at row:" << index.row();
    currentIMModel_->remove(index.row());
}

void IMConfigOperation::move(int from, int to) {
    qCInfo(fcitx5IMConfig) << "Moving IM from" << from << "to" << to;
    currentIMModel_->move(from, to);
}

void IMConfigOperation::reloadGroup() {
    qCInfo(fcitx5IMConfig) << "Reloading input method groups.";
    if (!dbus_->controller()) {
        qCWarning(fcitx5IMConfig) << "Cannot reload groups, DBus controller not available.";
        return;
    }
    auto call = dbus_->controller()->InputMethodGroups();
    auto watcher = new QDBusPendingCallWatcher(call, this);
    watcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *watcher) {
                fetchGroupsFinished(watcher);
            });
}

void IMConfigOperation::availabilityChanged() {
    qCDebug(fcitx5IMConfig) << "Availability changed";
    if (dbus_->available()) {
        reloadGroup();

        // Fetch the active group as well as the group list. Without loading its
        // InputMethodGroupInfo, imEntries_ remains empty and the management UI
        // incorrectly shows no configured input methods.
        // CurrentInputMethodGroup exists on newer Fcitx5, but may be absent
        // from the installed generated FcitxQtControllerProxy headers.
        QDBusMessage currentGroupMessage = QDBusMessage::createMethodCall(
            dbus_->controller()->service(), dbus_->controller()->path(),
            dbus_->controller()->interface(), QStringLiteral("CurrentInputMethodGroup"));
        auto currentGroupCall = QDBusConnection::sessionBus().asyncCall(currentGroupMessage);
        auto currentGroupWatcher = new QDBusPendingCallWatcher(currentGroupCall, this);
        currentGroupWatcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
        connect(currentGroupWatcher, &QDBusPendingCallWatcher::finished, this,
                [this](QDBusPendingCallWatcher *watcher) {
                    const quint64 gen = watcher->property("generation").toULongLong();
                    QDBusPendingReply<QString> reply = *watcher;
                    watcher->deleteLater();
                    if (gen != dbus_->generation()) {
                        qCWarning(fcitx5IMConfig) << "Ignoring stale current-group reply (generation mismatch)";
                        return;
                    }
                    if (reply.isError()) {
                        qCWarning(fcitx5IMConfig) << "Failed to get current input method group:" << reply.error().message();
                        return;
                    }
                    if (reply.value().isEmpty()) {
                        qCWarning(fcitx5IMConfig) << "Fcitx returned an empty current input method group";
                        return;
                    }
                    setCurrentGroup(reply.value());
                });

        auto imcall = dbus_->controller()->AvailableInputMethods();
        auto imcallwatcher = new QDBusPendingCallWatcher(imcall, this);
        imcallwatcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
        connect(imcallwatcher, &QDBusPendingCallWatcher::finished, this,
                &IMConfigOperation::fetchInputMethodsFinished);
        auto checkUpdate = dbus_->controller()->CheckUpdate();
        auto checkUpdateWatcher = new QDBusPendingCallWatcher(checkUpdate, this);
        checkUpdateWatcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
        connect(checkUpdateWatcher, &QDBusPendingCallWatcher::finished, this,
                &IMConfigOperation::checkUpdateFinished);
    }
}

void IMConfigOperation::fetchInputMethodsFinished(QDBusPendingCallWatcher *watcher) {
    qCDebug(fcitx5IMConfig) << "Processing fetched input methods";
    QDBusPendingReply<FcitxQtInputMethodEntryList> ims = *watcher;
    quint64 gen = watcher->property("generation").toULongLong();
    watcher->deleteLater();
    if (gen != dbus_->generation()) {
        qCWarning(fcitx5IMConfig) << "Ignoring stale input methods reply (generation mismatch)";
        return;
    }
    if (!ims.isError()) {
        qCDebug(fcitx5IMConfig) << "Fetched" << ims.value().count() << "available input methods";
        allIMs_ = ims.value();
        updateIMList();
    }
}

void IMConfigOperation::fetchGroupsFinished(QDBusPendingCallWatcher *watcher) {
    qCDebug(fcitx5IMConfig) << "Processing fetched groups";
    QDBusPendingReply<QStringList> reply = *watcher;
    quint64 gen = watcher->property("generation").toULongLong();
    watcher->deleteLater();
    if (gen != dbus_->generation()) {
        qCWarning(fcitx5IMConfig) << "Ignoring stale groups reply (generation mismatch)";
        return;
    }
    if (!reply.isError()) {
        groups_ = reply.value();
        Q_EMIT groupsChanged(groups_);
    }
}

void IMConfigOperation::checkUpdateFinished(QDBusPendingCallWatcher *watcher) {
    qCDebug(fcitx5IMConfig) << "Entering checkUpdateFinished";
    QDBusPendingReply<bool> reply = *watcher;
    quint64 gen = watcher->property("generation").toULongLong();
    watcher->deleteLater();
    if (gen != dbus_->generation()) {
        qCWarning(fcitx5IMConfig) << "Ignoring stale checkUpdate reply (generation mismatch)";
        return;
    }
    const bool needUpdate = !reply.isError() && reply.value();
    if (needUpdate_ != needUpdate) {
        needUpdate_ = needUpdate;
        Q_EMIT needUpdateChanged(needUpdate_);
    }
}

void IMConfigOperation::setCurrentGroup(const QString &name) {
    qCDebug(fcitx5IMConfig) << "Setting current group to:" << name;
    if (dbus_->available() && !name.isEmpty()) {
        auto call = dbus_->controller()->InputMethodGroupInfo(name);
        lastGroup_ = name;
        Q_EMIT currentGroupChanged(lastGroup_);
        auto watcher = new QDBusPendingCallWatcher(call, this);
        watcher->setProperty("generation", QVariant::fromValue(dbus_->generation()));
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                &IMConfigOperation::fetchGroupInfoFinished);
    }
}

void IMConfigOperation::fetchGroupInfoFinished(QDBusPendingCallWatcher *watcher) {
    qCDebug(fcitx5IMConfig) << "Processing group info for:" << lastGroup_;
    quint64 gen = watcher->property("generation").toULongLong();
    watcher->deleteLater();
    if (gen != dbus_->generation()) {
        qCWarning(fcitx5IMConfig) << "Ignoring stale group info reply (generation mismatch)";
        return;
    }
    needSave_ = false;
    QDBusPendingReply<QString, FcitxQtStringKeyValueList> reply = *watcher;
    if (!reply.isError()) {
        defaultLayout_ = reply.argumentAt<0>();
        imEntries_ = reply.argumentAt<1>();
    } else {
        defaultLayout_.clear();
        imEntries_.clear();
    }
    Q_EMIT defaultLayoutChanged();

    updateIMList();
}

void IMConfigOperation::emitChanged() {
    needSave_ = true;
    Q_EMIT changed();
}

void IMConfigOperation::updateIMList(bool excludeCurrent) {
    if (!excludeCurrent) {
        currentIMModel_->filterIMEntryList(allIMs_, imEntries_);
    }
    internalAvailIMModel_->filterIMEntryList(allIMs_, imEntries_);
    availIMModel_->filterIMEntryList(allIMs_, imEntries_);

    Q_EMIT imListChanged();
}

void IMConfigOperation::addGroup(const QString &name) {
    qCDebug(fcitx5IMConfig) << "Adding new input method group:" << name;
    if (!name.isEmpty() && dbus_->controller()) {
        auto call = dbus_->controller()->AddInputMethodGroup(name);
        auto watcher = new QDBusPendingCallWatcher(call, this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this](QDBusPendingCallWatcher *watcher) {
                    watcher->deleteLater();
                    if (!watcher->isError()) {
                        reloadGroup();
                    }
                });
    }
}

void IMConfigOperation::deleteGroup(const QString &name) {
    qCDebug(fcitx5IMConfig) << "Deleting input method group:" << name;
    if (!dbus_->controller()) {
        qCWarning(fcitx5IMConfig) << "Cannot delete group, DBus controller not available.";
        return;
    }
    auto call = dbus_->controller()->RemoveInputMethodGroup(name);
    auto watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *watcher) {
                watcher->deleteLater();
                if (!watcher->isError()) {
                    reloadGroup();
                }
            });
}

void IMConfigOperation::refresh() {
    qCDebug(fcitx5IMConfig) << "Refreshing input method configuration";
    if (!dbus_->controller()) {
        qCWarning(fcitx5IMConfig) << "Cannot refresh, DBus controller not available.";
        return;
    }
    auto call = dbus_->controller()->Refresh();
    auto watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *watcher) {
                watcher->deleteLater();
                if (!watcher->isError()) {
                    load();
                }
            });
}

void IMConfigOperation::restart() {
    qCDebug(fcitx5IMConfig) << "Restarting input method service";
    if (!dbus_->controller()) {
        qCWarning(fcitx5IMConfig) << "Cannot restart, DBus controller not available.";
        return;
    }
    dbus_->controller()->Restart();
}

}   // namespace fcitx5configtool
}   // namespace deepin
