// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FCITX5CONFIGTOOL_H
#define FCITX5CONFIGTOOL_H

#include "fcitx5configproxy.h"
#include "fcitx5addonsproxy.h"
#include "imlistmodel.h"
#include "immodel.h"


#include <QObject>
#include <QVariant>
#include <QVariantMap>

namespace dccV25 {
class KeyboardController;
}

namespace deepin {
namespace fcitx5configtool {
class Fcitx5ConfigToolWorkerPrivate;
class Fcitx5ConfigToolWorker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Fcitx5ConfigProxy *fcitx5ConfigProxy READ fcitx5ConfigProxy NOTIFY requestConfigFinished)
    Q_PROPERTY(Fcitx5AddonsProxy *fcitx5AddonsProxy READ fcitx5AddonsProxy NOTIFY requestAddonsFinished)
    Q_PROPERTY(dccV25::KeyboardController *keyboardController READ keyboardController CONSTANT)

public:
    explicit Fcitx5ConfigToolWorker(QObject *parent = nullptr);

    Fcitx5ConfigProxy *fcitx5ConfigProxy() const;
    Fcitx5AddonsProxy *fcitx5AddonsProxy() const;
    dccV25::KeyboardController *keyboardController() const;
    Q_INVOKABLE void showAddonSettingsDialog(const QString &addonStr, const QString &title);
    Q_INVOKABLE IMListModel *imlistModel() const;
    Q_INVOKABLE IMProxyModel *imProxyModel() const;
    Q_INVOKABLE void openDeepinAppStore() const;
    Q_INVOKABLE void showIMSettingsDialog(int index);
    Q_INVOKABLE void addIM(int index);
    Q_INVOKABLE QObject *createConfigProxy(const QString &configPath);
    Q_INVOKABLE void launchExternalProgram(const QString &program);

Q_SIGNALS:
    void requestConfigFinished();
    void requestAddonsFinished();
    void requestOpenConfigPage(const QString &configPath, const QString &title);

protected Q_SLOTS:
    void init();

private:
    friend class Fcitx5ConfigToolWorkerPrivate;
    Fcitx5ConfigToolWorkerPrivate *const d;
};
}   // namespace fcitx5configtool
}   // namespace deepin

#endif   // FCITX5CONFIGTOOL_H
