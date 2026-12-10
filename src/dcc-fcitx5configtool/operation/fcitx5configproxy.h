// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FCITX5CONFIGPROXY_H
#define FCITX5CONFIGPROXY_H

#include <QMap>
#include <QObject>
#include <QFont>
#include <QVariant>

class QDBusPendingCallWatcher;

namespace deepin {
namespace fcitx5configtool {
class Fcitx5ConfigProxyPrivate;
class Fcitx5Connection;
class Fcitx5ConfigProxy : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool saveTriggered READ saveTriggered NOTIFY saveTriggeredChanged)

public:
    explicit Fcitx5ConfigProxy(Fcitx5Connection *dbus,
                         const QString &path,
                         QObject *parent = nullptr);
    ~Fcitx5ConfigProxy();

    void clear();

    bool saveTriggered() const;

Q_SIGNALS:
    void requestConfigFinished();
    void saveTriggeredChanged();
    void saveFinished(bool success);

public Q_SLOTS:
    QVariant value(const QString &path) const;
    void setValue(const QString &path, const QVariant &value, bool isKey = false);
    void setConfigOptionValue(const QString &path, const QVariant &value, const QString &optionType);
    void save();
    QVariantList globalConfigTypes() const;
    QVariantList globalConfigOptions(const QString &type, bool all = false) const;
    QVariant globalConfigOption(const QString &type, const QString &option) const;
    void restoreDefault(const QString &type);
    QVariantList configTypes() const;
    QVariantList configOptions(const QString &typeName, bool all = false) const;
    QVariantList configDefaultOptions(const QString &typeName) const;
    QVariant configOption(const QString &typeName, const QString &optionName) const;
    void requestConfig(bool sync, bool fromSave = false);
    Q_INVOKABLE QString serializeFont(const QFont &font) const;
    Q_INVOKABLE QFont deserializeFont(const QString &text) const;

private Q_SLOTS:
    void onRequestConfigFinished(QDBusPendingCallWatcher *watcher);

private:
    friend class Fcitx5ConfigProxyPrivate;
    Fcitx5ConfigProxyPrivate *const d;
    bool m_saveTriggered = false;
};
}   // namespace fcitx5configtool
}   // namespace deepin

#endif // !FCITX5CONFIGPROXY_H
