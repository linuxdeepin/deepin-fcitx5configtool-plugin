// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FCITX5CONNECTION_H
#define FCITX5CONNECTION_H

#include <QObject>
#include <fcitxqtcontrollerproxy.h>
#include <fcitxqtwatcher.h>

namespace deepin {
namespace fcitx5configtool {

class Fcitx5Connection : public QObject
{
    Q_OBJECT

public:
    explicit Fcitx5Connection(QObject *parent = nullptr);
    ~Fcitx5Connection();

    bool available() const { return controller_ != nullptr; }
    fcitx::FcitxQtControllerProxy *controller() { return controller_; }

    quint64 generation() const { return generation_; }

Q_SIGNALS:
    void availabilityChanged(bool avail);

private Q_SLOTS:
    void fcitxAvailabilityChanged(bool avail);

private:
    fcitx::FcitxQtWatcher *watcher_;
    fcitx::FcitxQtControllerProxy *controller_ = nullptr;
    quint64 generation_ = 0;
};

}   // namespace fcitx5configtool
}   // namespace deepin

#endif   // FCITX5CONNECTION_H
