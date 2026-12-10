// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QtTest>
#include <QTimer>
#include <QPointer>

#include "../configdialog.cpp"

namespace {

ConfigOption option(const QString &name, const QString &type, const QVariantMap &properties = {})
{
    ConfigOption result;
    result.setName(name);
    result.setDescription(name);
    result.setType(type);
    result.setProperties(properties);
    return result;
}

fcitx::FcitxQtConfigType configType(const QString &name, const ConfigOptionList &options)
{
    fcitx::FcitxQtConfigType result;
    result.setName(name);
    result.setOptions(options);
    return result;
}

class ConfigDialogTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void failedLoadCannotSave()
    {
        QWidget parent;
        ConfigDialogImpl dialog(QStringLiteral("fcitx://config/test"), QStringLiteral("Test"), &parent, true);
        QVERIFY(!dialog.configLoaded_);
        QVERIFY(!dialog.buttons_->button(QDialogButtonBox::Ok)->isEnabled());
        QVERIFY(!dialog.buttons_->button(QDialogButtonBox::RestoreDefaults)->isEnabled());
        // A GetConfig failure can leave a controller object behind; save must
        // still be blocked when the configuration was never loaded.
        dialog.controller_ = new fcitx::FcitxQtControllerProxy(
            QStringLiteral("org.fcitx.Fcitx5"), QStringLiteral("/controller"),
            QDBusConnection(QStringLiteral("unconnected-configdialog-test")), &dialog);
        dialog.save();
        QVERIFY(dialog.value_.isEmpty());
    }

    void listItemsUseTheirActualSubtype()
    {
        QWidget parent;
        ConfigDialogImpl dialog(QStringLiteral("fcitx://config/test"), QStringLiteral("Test"), &parent, true);
        const QVariantMap properties{
            {QStringLiteral("ListConstrain"), QVariantMap{
                {QStringLiteral("Enum"), QVariantMap{{QStringLiteral("0"), QStringLiteral("custom")}}},
                {QStringLiteral("EnumI18n"), QVariantMap{{QStringLiteral("0"), QStringLiteral("Custom label")}}}}}};
        const auto enumOption = option(QStringLiteral("Backends"), QStringLiteral("List|Enum"), properties);
        auto structOption = option(QStringLiteral("Items"), QStringLiteral("List|Entry"),
                                   {{QStringLiteral("ListDisplayOption"), QStringLiteral("Key")}});
        dialog.types_ = {configType(QStringLiteral("Root"), {enumOption, structOption}),
                         configType(QStringLiteral("Entry"), {option(QStringLiteral("Key"), QStringLiteral("String"))})};
        dialog.value_ = {
            {QStringLiteral("Backends"), QVariantMap{{QStringLiteral("0"), QStringLiteral("custom")}}},
            {QStringLiteral("Items"), QVariantMap{{QStringLiteral("0"), QVariantMap{{QStringLiteral("Key"), QStringLiteral("visible")}}}}}};
        dialog.buildForm();
        const auto lists = dialog.findChildren<QListWidget *>();
        QCOMPARE(lists.size(), 2);
        QCOMPARE(lists.at(0)->item(0)->text(), QStringLiteral("Custom label"));
        QCOMPARE(lists.at(1)->item(0)->text(), QStringLiteral("visible"));
    }

    void nestedShortcutEditDoesNotRebuildMainForm()
    {
        QWidget parent;
        ConfigDialogImpl dialog(QStringLiteral("fcitx://config/test"), QStringLiteral("Test"), &parent, true);
        const auto nestedList = option(QStringLiteral("Items"), QStringLiteral("List|Entry"));
        dialog.types_ = {configType(QStringLiteral("Root"), {option(QStringLiteral("Main"), QStringLiteral("String"))}),
                         configType(QStringLiteral("Entry"), {option(QStringLiteral("Keys"), QStringLiteral("List|Key"))})};
        dialog.value_ = {{QStringLiteral("Main"), QStringLiteral("preserve")}};
        dialog.buildForm();
        QPointer<QLineEdit> mainEdit = dialog.findChild<QLineEdit *>();
        QVERIFY(mainEdit);
        QVariant entry = QVariantMap{{QStringLiteral("Keys"), QVariantMap{}}};
        bool exercised = false;
        QTimer::singleShot(0, [&] {
            auto *sub = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!sub) return;
            for (auto *button : sub->findChildren<QToolButton *>()) {
                if (button->toolTip() == ConfigDialogImpl::tr("Add")) {
                    button->click();
                    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                    const auto keys = sub->findChildren<fcitx::FcitxQtKeySequenceWidget *>();
                    if (keys.size() == 1) {
                        keys.first()->setKeySequence({fcitx::Key("Control+space")});
                        for (auto *remove : sub->findChildren<QToolButton *>()) {
                            if (remove->toolTip() == ConfigDialogImpl::tr("Remove") && !remove->isHidden()) {
                                remove->click();
                                exercised = true;
                                break;
                            }
                        }
                    }
                    break;
                }
            }
            sub->accept();
        });
        QVERIFY(dialog.editListItem(nestedList, entry));
        QVERIFY(exercised);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(mainEdit);
        QCOMPARE(mainEdit->text(), QStringLiteral("preserve"));
        QCOMPARE(dialog.value_.value(QStringLiteral("Main")).toString(), QStringLiteral("preserve"));
        QVERIFY(entry.toMap().value(QStringLiteral("Keys")).toMap().isEmpty());
    }

    void shortcutRemoveButtonTracksCapture()
    {
        QWidget parent;
        ConfigDialogImpl dialog(QStringLiteral("fcitx://config/test"), QStringLiteral("Test"), &parent, true);
        dialog.types_ = {configType(QStringLiteral("Root"), {option(QStringLiteral("Keys"), QStringLiteral("List|Key"))})};
        dialog.value_ = {{QStringLiteral("Keys"), QVariantMap{}}};
        dialog.buildForm();
        auto *key = dialog.findChild<fcitx::FcitxQtKeySequenceWidget *>();
        QVERIFY(key);
        QToolButton *remove = nullptr;
        for (auto *button : dialog.findChildren<QToolButton *>())
            if (button->toolTip() == ConfigDialogImpl::tr("Remove")) remove = button;
        QVERIFY(remove);
        QVERIFY(remove->isHidden());
        key->setKeySequence({fcitx::Key("Control+space")});
        QVERIFY(!remove->isHidden());
        remove->click();
        QCOMPARE(dialog.value_.value(QStringLiteral("Keys")).toMap().size(), 0);
    }
};

} // namespace

QTEST_MAIN(ConfigDialogTest)
#include "configdialog_test.moc"
