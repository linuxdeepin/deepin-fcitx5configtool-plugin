// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fcitx5connection.h"

#include <QLoggingCategory>

Q_LOGGING_CATEGORY(fcitx5Connection, "fcitx5.configtool.connection")

namespace deepin {
namespace fcitx5configtool {
using namespace fcitx;

Fcitx5Connection::Fcitx5Connection(QObject *parent)
    : QObject(parent)
    , watcher_(new FcitxQtWatcher(QDBusConnection::sessionBus(), this))
{
    qCDebug(fcitx5Connection) << "Initializing Fcitx5Connection with session bus";
    registerFcitxQtDBusTypes();
    connect(watcher_, &FcitxQtWatcher::availabilityChanged, this,
            &Fcitx5Connection::fcitxAvailabilityChanged);
    watcher_->watch();
}

Fcitx5Connection::~Fcitx5Connection()
{
    qCDebug(fcitx5Connection) << "Destroying Fcitx5Connection";
    watcher_->unwatch();
}

void Fcitx5Connection::fcitxAvailabilityChanged(bool avail)
{
    qCInfo(fcitx5Connection) << "Fcitx DBus availability changed to:" << avail;
    ++generation_;
    delete controller_;
    controller_ = nullptr;

    if (avail) {
        qCInfo(fcitx5Connection) << "Fcitx DBus service available, service name:"
                                 << watcher_->serviceName();
        controller_ =
            new FcitxQtControllerProxy(watcher_->serviceName(), "/controller",
                                       watcher_->connection(), this);
        controller_->setTimeout(3000);
    }

    Q_EMIT availabilityChanged(avail);
}

}   // namespace fcitx5configtool
}   // namespace deepin
