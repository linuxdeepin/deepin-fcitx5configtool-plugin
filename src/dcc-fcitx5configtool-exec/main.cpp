// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
// CLI entry point for the standalone Qt Widgets configuration process.
#include "configdialog.h"

#include <QCommandLineParser>
#include <QDebug>
#include <QLocale>
#include <DApplication>
#include <fcitxqtdbustypes.h>

int main(int argc, char **argv)
{
    Dtk::Widget::DApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("dcc-fcitx5configtool-exec"));
    // This process hosts exactly one standalone settings dialog. Do not leave
    // its event loop alive if the last top-level window is closed.
    app.setQuitOnLastWindowClosed(true);

    const QList<QLocale> localeFallback{QLocale::system()};

    // Loads DTK, Qt, QtBase and this executable's own catalog from the
    // standard DApplication translation locations.
    const bool translationsLoaded = app.loadTranslator(localeFallback);
    qInfo() << "Translation load status:" << translationsLoaded
            << "application=" << app.applicationName()
            << "locale=" << QLocale::system().name();

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption uriOption({"u", "uri"}, QObject::tr("Config URI"), "uri");
    QCommandLineOption titleOption({"t", "title"}, QObject::tr("Dialog title"), "title");
    parser.addOption(uriOption);
    parser.addOption(titleOption);
    parser.process(app);

    const QString uri = parser.value(uriOption);
    if (uri.isEmpty()) return 2;
    fcitx::registerFcitxQtDBusTypes();
    return fcitx5configtool::runConfigDialog(uri, parser.value(titleOption));
}
