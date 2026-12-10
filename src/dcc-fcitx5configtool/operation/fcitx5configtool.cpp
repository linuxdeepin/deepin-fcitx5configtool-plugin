// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fcitx5configtool.h"
#include "private/fcitx5configtool_p.h"
#include "fcitx5configproxy.h"
#include "fcitx5addonsproxy.h"
#include "keyboardcontroller.h"

#include "fcitx5connection.h"
#include "imconfigoperation.h"

#include <dde-control-center/dccfactory.h>

#include <fcitxqtdbustypes.h>

#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QtQml/QQmlEngine>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QProcess>
#include <memory>

#include <DDBusSender>
#include <DUtil>

Q_LOGGING_CATEGORY(configTool, "fcitx5.configtool.main")

namespace deepin {
namespace fcitx5configtool {

static QString dccLayoutToFcitxIMKey(const QString &key) {
    // DCC: "fr;" or "fr;bepo" -> fcitx5: "keyboard-fr" or "keyboard-fr-bepo"
    QString stripped = key;
    stripped.replace(';', '-');
    while (stripped.endsWith('-')) stripped.chop(1);
    return QStringLiteral("keyboard-") + stripped;
}
static QString fcitxIMKeyToDccLayout(const QString &imKey) {
    const QString prefix = QStringLiteral("keyboard-");
    if (!imKey.startsWith(prefix)) return QString();
    // fcitx5: "keyboard-fr-bepo" -> DCC: "fr;bepo"
    QString stripped = imKey.mid(prefix.length());
    int dashPos = stripped.indexOf('-');
    if (dashPos < 0) {
        return stripped + ';';
    }
    return stripped.left(dashPos) + ';' + stripped.mid(dashPos + 1);
}

static int indexOfEntry(const fcitx::FcitxQtStringKeyValueList &entries, const QString &key) {
    for (int i = 0; i < entries.size(); ++i)
        if (entries[i].key() == key) return i;
    return -1;
}

struct SyncGuard {
    bool &flag;
    SyncGuard(bool &f) : flag(f) { flag = true; }
    ~SyncGuard() { flag = false; }
    SyncGuard(const SyncGuard &) = delete;
    SyncGuard &operator=(const SyncGuard &) = delete;
};

static QString kFcitxConfigGlobalPath = "fcitx://config/global";
#ifdef BUILD_UOS
static const QString kSogouAddonUniqueName = "com.sogou.ime.ng.fcitx5.uos-addon";
static const QString kSogouIMUniqueName = "com.sogou.ime.ng.fcitx5.uos";
static const QString kSogouConfigureAppId = "com.sogou.ime.ng.fcitx5.uos.configurer";
#else
static const QString kSogouAddonUniqueName = "com.sogou.ime.ng.fcitx5.deepin-addon";
static const QString kSogouIMUniqueName = "com.sogou.ime.ng.fcitx5.deepin";
static const QString kSogouConfigureAppId = "com.sogou.ime.ng.fcitx5.deepin.configurer";
#endif

Fcitx5ConfigToolWorkerPrivate::Fcitx5ConfigToolWorkerPrivate(Fcitx5ConfigToolWorker *parent)
    : QObject(parent), q(parent)
{
    qCDebug(configTool) << "Entering Fcitx5ConfigToolWorkerPrivate constructor";
}

void Fcitx5ConfigToolWorkerPrivate::init()
{
    qCDebug(configTool) << "Entering Fcitx5ConfigToolWorkerPrivate::init";
    dbusProvider = new Fcitx5Connection(this);
    imConfig = new IMConfigOperation(dbusProvider, this);
    configProxy = new Fcitx5ConfigProxy(dbusProvider, kFcitxConfigGlobalPath, this);
    addonsProxy = new Fcitx5AddonsProxy(dbusProvider, this);
    imListModel = new IMListModel(this);
    imListModel->resetData(imConfig->currentIMModel());
    keyboardController = new dccV25::KeyboardController(this);

    initConnect();
    qCDebug(configTool) << "Exiting Fcitx5ConfigToolWorkerPrivate::init";
}

void Fcitx5ConfigToolWorkerPrivate::initConnect()
{
    qCDebug(configTool) << "Entering Fcitx5ConfigToolWorkerPrivate::initConnect";
    connect(dbusProvider, &Fcitx5Connection::availabilityChanged, this, [this](bool avail) {
        qCInfo(configTool) << "DBus availability changed:" << avail;
        if (avail) {
            configProxy->requestConfig(false);
            addonsProxy->load();
            connect(dbusProvider->controller(), &fcitx::FcitxQtControllerProxy::InputMethodGroupsChanged,
                    this, [this]() {
                if (!m_syncInProgress) imConfig->load();
            }, Qt::UniqueConnection);
        } else {
            configProxy->clear();
            addonsProxy->clear();
        }
    });
    connect(imConfig, &IMConfigOperation::imListChanged, this, [=]() {
        qCInfo(configTool) << "IM list changed, resetting model. New count:" << imConfig->currentIMModel()->rowCount();
        imListModel->resetData(imConfig->currentIMModel());
    });

    connect(imListModel, &IMListModel::requestRemove, this, [this](int index) {
        qCInfo(configTool) << "Request to remove IM at index:" << index;
        imConfig->removeIM(index);
        imConfig->save();
    });

    connect(imListModel, &IMListModel::requestMove, this, [this](int from, int to) {
        qCInfo(configTool) << "Request to move IM from" << from << "to" << to;
        imConfig->move(from, to);
        imConfig->save();
    });

    connect(configProxy, &Fcitx5ConfigProxy::requestConfigFinished, q, &Fcitx5ConfigToolWorker::requestConfigFinished);
    connect(addonsProxy, &Fcitx5AddonsProxy::requestAddonsFinished, q, &Fcitx5ConfigToolWorker::requestAddonsFinished);

    connect(keyboardController, &dccV25::KeyboardController::currentLayoutSet, this,
            [this](const QString &key) {
        if (!m_syncInProgress) syncCurrentLayoutToFcitx5(key);
    });

    connect(keyboardController, &dccV25::KeyboardController::layoutDeleted, this,
            [this](const QString &key, bool isCurrent) {
        if (!m_syncInProgress && isCurrent) syncLayoutDeletedFromFcitx5(key);
    });

    connect(imConfig, &IMConfigOperation::imListChanged, this, [this]() {
        if (!m_syncInProgress) syncFcitx5FirstKeyboardToDCC();
        if (!m_pendingLayoutKey.isEmpty()) {
            QString key = m_pendingLayoutKey;
            syncCurrentLayoutToFcitx5(key);
        }
    });

    configProxy->requestConfig(false);
    addonsProxy->load();
    qCDebug(configTool) << "Exiting Fcitx5ConfigToolWorkerPrivate::initConnect";
}

Fcitx5ConfigToolWorker::Fcitx5ConfigToolWorker(QObject *parent)
    : QObject(parent), d(new Fcitx5ConfigToolWorkerPrivate(this))
{
    qCDebug(configTool) << "Entering Fcitx5ConfigToolWorker constructor";
    // QML invokes imProxyModel() through the worker meta-object. Register the
    // concrete QObject pointer name used by the invokable return signature so
    // Qt can marshal the return value into a QML object wrapper.
    qRegisterMetaType<IMProxyModel *>("IMProxyModel*");
    qmlRegisterType<Fcitx5ConfigProxy>("org.deepin.dcc.fcitx5configtool", 1, 0, "Fcitx5ConfigProxy");
    qmlRegisterType<Fcitx5AddonsProxy>("org.deepin.dcc.fcitx5configtool", 1, 0, "Fcitx5AddonsProxy");
    QMetaObject::invokeMethod(this, "init", Qt::QueuedConnection);
    qCDebug(configTool) << "Exiting Fcitx5ConfigToolWorker constructor";
}

void Fcitx5ConfigToolWorker::init()
{
    qCDebug(configTool) << "Entering Fcitx5ConfigToolWorker::init";
    d->init();
    qCDebug(configTool) << "Exiting Fcitx5ConfigToolWorker::init";
}

Fcitx5ConfigProxy *Fcitx5ConfigToolWorker::fcitx5ConfigProxy() const
{
    // qCDebug(configTool) << "Accessing fcitx5ConfigProxy";
    return d->configProxy;
}

Fcitx5AddonsProxy *Fcitx5ConfigToolWorker::fcitx5AddonsProxy() const
{
    // qCDebug(configTool) << "Accessing fcitx5AddonsProxy";
    return d->addonsProxy;
}

dccV25::KeyboardController *Fcitx5ConfigToolWorker::keyboardController() const
{
    return d->keyboardController;
}


static void launchConfigDialog(const QString &uri, const QString &title)
{
    QString executable = QString::fromLocal8Bit(DCC_CONFIGTOOL_EXEC_PATH) +
                         QStringLiteral("/dcc-fcitx5configtool-exec");
    const QStringList args{QStringLiteral("-u"), uri, QStringLiteral("-t"), title};
    qCInfo(configTool) << "Launching standalone widget config editor:" << executable << args;
    if (!QProcess::startDetached(executable, args))
        qCWarning(configTool) << "Failed to launch standalone widget config editor:" << executable;
}

void Fcitx5ConfigToolWorker::showAddonSettingsDialog(const QString &addonStr, const QString &title)
{
    qCDebug(configTool) << "Showing addon settings dialog for:" << addonStr << "title:" << title;
    if (addonStr.isEmpty() || !d->addonsProxy) {
        qCWarning(configTool) << "Invalid request: addon string is empty or addonsProxy is null.";
        return;
    }

    if (addonStr == kSogouAddonUniqueName) {
        qCInfo(configTool) << "Launching Sogou specific configurer.";
        DDBusSender()
                .service("org.desktopspec.ApplicationManager1")
                .path(QStringLiteral("/org/desktopspec/ApplicationManager1/") + DUtil::escapeToObjectPath(kSogouConfigureAppId))
                .interface("org.desktopspec.ApplicationManager1.Application")
                .method("Launch")
                .arg(QString(""))
                .arg(QStringList())
                .arg(QVariantMap())
                .call();
        return;
    }

    const QString configPath = QStringLiteral("fcitx://config/addon/") + addonStr;
    launchConfigDialog(configPath, title.isEmpty() ? addonStr : title);
}

void Fcitx5ConfigToolWorker::openDeepinAppStore() const
{
    qCInfo(configTool) << "Request to open Deepin App Store.";
    DDBusSender()
            .service("org.desktopspec.ApplicationManager1")
            .path(QStringLiteral("/org/desktopspec/ApplicationManager1/") + DUtil::escapeToObjectPath(QStringLiteral("deepin-app-store")))
            .interface("org.desktopspec.ApplicationManager1.Application")
            .method("Launch")
            .arg(QString(""))
            .arg(QStringList())
            .arg(QVariantMap())
            .call();
}

void Fcitx5ConfigToolWorker::showIMSettingsDialog(int index)
{
    qCInfo(configTool) << "Request to show IM settings dialog for index:" << index;
    if (!d->imConfig) {
        qCWarning(configTool) << "Cannot show IM settings dialog: imConfig is null.";
        return;
    }

    auto item = d->imConfig->currentIMModel()->index(index);
    QString uniqueName = item.data(FcitxIMUniqueNameRole).toString();

    if (uniqueName == kSogouIMUniqueName) {
        qCInfo(configTool) << "Launching Sogou specific IM configurer.";
        DDBusSender()
                .service("org.desktopspec.ApplicationManager1")
                .path(QStringLiteral("/org/desktopspec/ApplicationManager1/") + DUtil::escapeToObjectPath(kSogouConfigureAppId))
                .interface("org.desktopspec.ApplicationManager1.Application")
                .method("Launch")
                .arg(QString(""))
                .arg(QStringList())
                .arg(QVariantMap())
                .call();
        return;
    }

    const QString configPath = QStringLiteral("fcitx://config/inputmethod/") + uniqueName;
    launchConfigDialog(configPath, item.data(Qt::DisplayRole).toString());
}

QObject *Fcitx5ConfigToolWorker::createConfigProxy(const QString &configPath)
{
    qCInfo(configTool) << "Creating config proxy for path:" << configPath;
    auto *proxy = new Fcitx5ConfigProxy(d->dbusProvider, configPath, this);
    proxy->requestConfig(false);
    return proxy;
}

void Fcitx5ConfigToolWorker::launchExternalProgram(const QString &program)
{
    qCInfo(configTool) << "Launching external program:" << program;
    if (program.isEmpty()) {
        qCWarning(configTool) << "External program command is empty.";
        return;
    }
    // Match the legacy ExternalOptionWidget command parsing so quoted paths
    // and arguments containing spaces remain intact.
    QStringList parts = QProcess::splitCommand(program);
    if (parts.isEmpty()) {
        qCWarning(configTool) << "No valid command found in:" << program;
        return;
    }
    const QString executable = parts.takeFirst();
    QProcess::startDetached(executable, parts);
}

void Fcitx5ConfigToolWorker::addIM(int index)
{
    qCInfo(configTool) << "Request to add IM at index:" << index;
    d->imConfig->addIM(index);
    d->imConfig->save();
    qCInfo(configTool) << "IM added and saved successfully.";
}

IMListModel *Fcitx5ConfigToolWorker::imlistModel() const
{
    qCDebug(configTool) << "Accessing imlistModel";
    Q_ASSERT(d->imListModel);
    return d->imListModel;
}

IMProxyModel *Fcitx5ConfigToolWorker::imProxyModel() const
{
    qCDebug(configTool) << "Accessing imProxyModel";
    return d->imConfig->availIMModel();
}

void Fcitx5ConfigToolWorkerPrivate::syncCurrentLayoutToFcitx5(const QString &layoutKey)
{
    if (!dbusProvider || !dbusProvider->controller()) {
        qCDebug(configTool) << "syncCurrentLayoutToFcitx5: controller not available, pending:" << layoutKey;
        m_pendingLayoutKey = layoutKey;
        return;
    }

    QString fcitxKey = dccLayoutToFcitxIMKey(layoutKey);

    const auto &entries = imConfig->imEntries();
    int existIndex = indexOfEntry(entries, fcitxKey);

    SyncGuard guard(m_syncInProgress);
    m_pendingLayoutKey.clear();

    bool needSave = false;
    if (existIndex > 0) {
        qCDebug(configTool) << "syncCurrentLayoutToFcitx5: move to front:" << fcitxKey;
        auto updatedEntries = entries;
        updatedEntries.move(existIndex, 0);
        imConfig->setIMEntries(updatedEntries);
        imConfig->emitChanged();
        needSave = true;
    } else if (existIndex < 0) {
        qCDebug(configTool) << "syncCurrentLayoutToFcitx5: prepend:" << fcitxKey;
        auto updatedEntries = entries;
        fcitx::FcitxQtStringKeyValue newEntry;
        newEntry.setKey(fcitxKey);
        updatedEntries.prepend(newEntry);
        imConfig->setIMEntries(updatedEntries);
        imConfig->emitChanged();
        needSave = true;
    }

    if (needSave) {
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(imConfig, &IMConfigOperation::saveFinished, this,
                [this, conn, fcitxKey](bool success) {
            QObject::disconnect(*conn);
            if (success && dbusProvider && dbusProvider->controller()) {
                dbusProvider->controller()->SetCurrentIM(fcitxKey);
            }
        });
        imConfig->save();
    } else {
        dbusProvider->controller()->SetCurrentIM(fcitxKey);
    }
}

void Fcitx5ConfigToolWorkerPrivate::syncLayoutDeletedFromFcitx5(const QString &layoutKey)
{
    if (!dbusProvider || !dbusProvider->controller()) return;

    QString fcitxKey = dccLayoutToFcitxIMKey(layoutKey);
    const auto &entries = imConfig->imEntries();
    int removedIndex = indexOfEntry(entries, fcitxKey);
    if (removedIndex < 0) return;

    qCDebug(configTool) << "syncLayoutDeletedFromFcitx5:" << fcitxKey;
    SyncGuard guard(m_syncInProgress);
    auto updatedEntries = entries;
    updatedEntries.removeAt(removedIndex);
    imConfig->setIMEntries(updatedEntries);
    imConfig->emitChanged();

    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(imConfig, &IMConfigOperation::saveFinished, this,
            [this, conn, updatedEntries](bool success) {
        QObject::disconnect(*conn);
        if (success && !updatedEntries.isEmpty() && dbusProvider && dbusProvider->controller()) {
            dbusProvider->controller()->SetCurrentIM(updatedEntries.first().key());
        }
    });
    imConfig->save();
}

void Fcitx5ConfigToolWorkerPrivate::syncFcitx5FirstKeyboardToDCC()
{
    if (!keyboardController || !imConfig) return;

    const auto &entries = imConfig->imEntries();
    QString firstKeyboardLayout;
    for (const auto &entry : entries) {
        QString dccKey = fcitxIMKeyToDccLayout(entry.key());
        if (!dccKey.isEmpty()) {
            firstKeyboardLayout = dccKey;
            break;
        }
    }

    if (firstKeyboardLayout.isEmpty()) return;

    if (!keyboardController->allLayoutsContains(firstKeyboardLayout)) {
        qCDebug(configTool) << "syncFcitx5FirstKeyboardToDCC: layout not in DCC:" << firstKeyboardLayout;
        return;
    }

    qCDebug(configTool) << "syncFcitx5FirstKeyboardToDCC:" << firstKeyboardLayout;
    SyncGuard guard(m_syncInProgress);
    if (!keyboardController->userLayoutsContains(firstKeyboardLayout)) {
        keyboardController->addUserLayout(firstKeyboardLayout);
    }
    keyboardController->setCurrentLayout(firstKeyboardLayout);
}

DCC_FACTORY_CLASS(Fcitx5ConfigToolWorker)
}   // namespace fcitx5configtool
}   // namespace deepin

#include "fcitx5configtool.moc"
