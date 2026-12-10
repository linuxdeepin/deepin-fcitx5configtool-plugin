// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FCITX5_CONFIGTOOL_WIDGET_CONFIGDIALOG_H
#define FCITX5_CONFIGTOOL_WIDGET_CONFIGDIALOG_H

#include <QString>
#include <memory>

class QWidget;

namespace fcitx5configtool {

// Public interface for the standalone widget editor. Widget construction and
// option-specific implementation are hidden behind a PIMPL to keep callers
// and the process entry point independent of the editor internals.
class ConfigDialog final
{
public:
    ConfigDialog(const QString &uri, const QString &title, QWidget *parent = nullptr);
    ~ConfigDialog();

    ConfigDialog(const ConfigDialog &) = delete;
    ConfigDialog &operator=(const ConfigDialog &) = delete;

    void show();
    int exec();

private:
    class Impl;
    std::unique_ptr<Impl> d;
};

int runConfigDialog(const QString &uri, const QString &title);

} // namespace fcitx5configtool

#endif
