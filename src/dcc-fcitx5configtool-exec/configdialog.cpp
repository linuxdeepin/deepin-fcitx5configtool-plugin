// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "configdialog.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QColorDialog>
#include <QGuiApplication>
#include <QHideEvent>
#include <QScreen>
#include <QWindow>
#include <QSet>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStyle>
#include <QSizePolicy>
#include <QFontDialog>
#include <QFont>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QInputDialog>
#include <QMessageBox>
#include <QGroupBox>
#include <functional>
#include <QLoggingCategory>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QToolButton>
#include <QIcon>
#include <QFrame>
#include <QProcess>
#include <QFileInfo>
#include <limits>
#include <QVBoxLayout>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <fcitx-utils/color.h>
#include <fcitxqtcontrollerproxy.h>
#include <fcitxqtdbustypes.h>
#include <fcitxqtkeysequencewidget.h>

#include <algorithm>

Q_LOGGING_CATEGORY(widgetEditor, "fcitx5.configtool.widget-editor")

#ifndef FCITX5_QT6_GUI_WRAPPER_PATH
#define FCITX5_QT6_GUI_WRAPPER_PATH ""
#endif

namespace {
using ConfigTypes = fcitx::FcitxQtConfigTypeList;
using ConfigOption = fcitx::FcitxQtConfigOption;
using ConfigOptionList = fcitx::FcitxQtConfigOptionList;

QVariant normalizeDbusValue(const QVariant &value)
{
    if (value.canConvert<QDBusArgument>()) {
        QVariantMap map;
        qvariant_cast<QDBusArgument>(value) >> map;
        QVariantMap normalized;
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            normalized.insert(it.key(), normalizeDbusValue(it.value()));
        return normalized;
    }
    if (value.metaType() == QMetaType::fromType<QDBusVariant>())
        return normalizeDbusValue(qvariant_cast<QDBusVariant>(value).variant());
    if (value.metaType() == QMetaType::fromType<QVariantMap>()) {
        QVariantMap normalized;
        const auto map = value.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            normalized.insert(it.key(), normalizeDbusValue(it.value()));
        return normalized;
    }
    if (value.metaType() == QMetaType::fromType<QVariantList>()) {
        QVariantList normalized;
        for (const auto &entry : value.toList()) normalized.append(normalizeDbusValue(entry));
        return normalized;
    }
    return value;
}

QVariantMap readMap(const QVariant &value)
{
    return normalizeDbusValue(value).toMap();
}

QVariant readPath(const QVariantMap &root, const QString &path)
{
    QVariant current = root;
    for (const auto &segment : path.split('/', Qt::SkipEmptyParts)) {
        const QVariantMap map = current.toMap();
        if (!map.contains(segment)) return {};
        current = map.value(segment);
    }
    return current;
}

void writeMapPath(QVariantMap &map, const QStringList &parts, qsizetype offset,
                  const QVariant &value)
{
    if (offset >= parts.size()) return;
    if (offset + 1 == parts.size()) {
        map.insert(parts[offset], value);
        return;
    }
    QVariantMap child = map.value(parts[offset]).toMap();
    writeMapPath(child, parts, offset + 1, value);
    map.insert(parts[offset], child);
}

void writePath(QVariantMap &root, const QString &path, const QVariant &value)
{
    writeMapPath(root, path.split('/', Qt::SkipEmptyParts), 0, value);
}

class TranslatedDialogButtonBox final : public QDialogButtonBox
{
public:
    TranslatedDialogButtonBox(const QString &okText, const QString &cancelText,
                              const QString &restoreText, QWidget *parent)
        : QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                               QDialogButtonBox::RestoreDefaults,
                           parent),
          okText_(okText), cancelText_(cancelText), restoreText_(restoreText)
    {
        applyTexts();
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QDialogButtonBox::showEvent(event);
        // The platform style can restore standard-button labels while showing
        // the button box. Apply the catalog strings after that polish step.
        applyTexts();
    }

private:
    void applyTexts()
    {
        button(QDialogButtonBox::Ok)->setText(okText_);
        button(QDialogButtonBox::Cancel)->setText(cancelText_);
        button(QDialogButtonBox::RestoreDefaults)->setText(restoreText_);
    }

    QString okText_;
    QString cancelText_;
    QString restoreText_;
};

class ConfigDialogImpl final : public QDialog
{
    Q_OBJECT
public:
    ConfigDialogImpl(QString uri, QString title, QWidget *parent = nullptr
#ifdef FCITX_CONFIG_DIALOG_TEST
                     , bool skipConfigLoad = false
#endif
                     )
        : QDialog(parent), uri_(std::move(uri)), title_(std::move(title))
    {
        setWindowTitle(title_);
        // Let the legacy form and button box determine the natural size.
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(9, 9, 9, 9);
        outer->setSpacing(6);
        scroll_ = new QScrollArea(this);
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setWidgetResizable(true);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        content_ = new QWidget(scroll_);
        contentLayout_ = new QVBoxLayout(content_);
        contentLayout_->setContentsMargins(9, 9, 9, 9);
        contentLayout_->setSpacing(0);
        scroll_->setWidget(content_);
        outer->addWidget(scroll_, 1);
        setWindowIcon(QIcon::fromTheme(QStringLiteral("fcitx")));
        buttons_ = new TranslatedDialogButtonBox(
            tr("&OK"), tr("&Cancel"), tr("Restore &Defaults"), this);
        outer->addWidget(buttons_);
        buttons_->button(QDialogButtonBox::Ok)->setEnabled(false);
        buttons_->button(QDialogButtonBox::RestoreDefaults)->setEnabled(false);
        connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
        // Also quit the standalone process when this dialog is finished. This
        // makes the helper lifetime explicitly follow its only top-level UI.
        if (!parent) {
            connect(this, &QDialog::finished, QCoreApplication::instance(),
                    &QCoreApplication::quit);
        }
        connect(buttons_, &QDialogButtonBox::accepted, this, &ConfigDialogImpl::save);
        connect(buttons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
                this, &ConfigDialogImpl::restoreDefaults);

#ifdef FCITX_CONFIG_DIALOG_TEST
        if (skipConfigLoad) return;
#endif
        auto *busInterface = QDBusConnection::sessionBus().interface();
        if (!busInterface) {
            showError(tr("Fcitx 5 is not running."));
            return;
        }
        const auto serviceReply = busInterface->serviceOwner(
            QStringLiteral("org.fcitx.Fcitx5"));
        const QString service = serviceReply.isValid() ? serviceReply.value() : QString();
        if (service.isEmpty()) {
            showError(tr("Fcitx 5 is not running."));
            return;
        }
        controller_ = new fcitx::FcitxQtControllerProxy(
            service, QStringLiteral("/controller"), QDBusConnection::sessionBus(), this);
        // The legacy ConfigWidget loaded synchronously before exec() showed the
        // dialog. Do the same here so the user never sees an empty form flash.
        controller_->setTimeout(3000);
        QDBusPendingReply<QDBusVariant, ConfigTypes> reply = controller_->GetConfig(uri_);
        reply.waitForFinished();
        if (reply.isError()) {
            showError(reply.error().message());
            return;
        }
        value_ = readMap(reply.argumentAt<0>().variant());
        types_ = reply.argumentAt<1>();
        defaults_.clear();
        if (types_.isEmpty()) {
            showError(tr("This component does not expose configurable options."));
            return;
        }
        collectDefaults(types_.first().name(), QString());
        buildForm();
        configLoaded_ = true;
        buttons_->button(QDialogButtonBox::Ok)->setEnabled(true);
        buttons_->button(QDialogButtonBox::RestoreDefaults)->setEnabled(true);
    }

protected:
    void hideEvent(QHideEvent *event) override
    {
        QDialog::hideEvent(event);
        // In the standalone process the root dialog is the entire UI. Some
        // platform window managers deliver a close request as a hide; terminate
        // then as well, but do not quit when the dialog is merely minimized.
        if (!parentWidget() && !isMinimized())
            QCoreApplication::quit();
    }

    void closeEvent(QCloseEvent *event) override
    {
        // Explicitly complete the dialog on a window-manager close request.
        // For the root dialog this also quits the standalone helper process;
        // nested option dialogs only close themselves.
        event->accept();
        done(QDialog::Rejected);
        if (!parentWidget())
            QCoreApplication::quit();
    }

    void showEvent(QShowEvent *event) override
    {
        QDialog::showEvent(event);
    }

private:
#ifdef FCITX_CONFIG_DIALOG_TEST
    friend class ConfigDialogTest;
#endif
    void showError(const QString &message)
    {
        contentLayout_->addWidget(new QLabel(tr("Unable to load settings: %1").arg(message), content_));
    }

    void launchAddonConfig(const QString &uri)
    {
        QStringList candidates;
        const QString configuredWrapper =
            QString::fromLocal8Bit(FCITX5_QT6_GUI_WRAPPER_PATH);
        if (!configuredWrapper.isEmpty())
            candidates.append(configuredWrapper);
        candidates.append(QCoreApplication::applicationDirPath() +
                          QStringLiteral("/fcitx5-qt6-gui-wrapper"));
        const QString fromPath = QStandardPaths::findExecutable(
            QStringLiteral("fcitx5-qt6-gui-wrapper"));
        if (!fromPath.isEmpty())
            candidates.append(fromPath);

        QString wrapper;
        for (const QString &candidate : candidates) {
            if (QFileInfo(candidate).isExecutable()) {
                wrapper = candidate;
                break;
            }
        }
        if (wrapper.isEmpty()) {
            qCWarning(widgetEditor) << "Fcitx Qt6 GUI wrapper not found; tried" << candidates;
            return;
        }

        QStringList args;
        if (QGuiApplication::platformName() == QLatin1String("xcb")) {
            const WId parentId = winId();
            if (parentId)
                args << QStringLiteral("-w") << QString::number(parentId);
        }
        args << uri;
        if (!QProcess::startDetached(wrapper, args))
            qCWarning(widgetEditor) << "Failed to launch Fcitx addon config wrapper" << wrapper << args;
    }

    const ConfigOptionList *optionsFor(const QString &name) const
    {
        for (const auto &type : types_) if (type.name() == name) return &type.options();
        return nullptr;
    }

    bool hasLegacyEditor(const ConfigOption &option) const
    {
        const QString type = option.type();
        if (type == QLatin1String("Integer") || type == QLatin1String("Boolean") ||
            type == QLatin1String("Key") || type == QLatin1String("Enum") ||
            type == QLatin1String("Color") || type == QLatin1String("External") ||
            type.startsWith(QLatin1String("List|")))
            return type != QLatin1String("External"); // ExternalOptionWidget is deliberately read/write/default no-op.
        if (type == QLatin1String("String")) return true;
        return false;
    }

    void collectDefaults(const QString &typeName, const QString &path)
    {
        const auto *options = optionsFor(typeName);
        if (!options) return;
        for (const auto &option : *options) {
            const QString optionPath = path.isEmpty() ? option.name() : path + '/' + option.name();
            if (optionsFor(option.type())) {
                collectDefaults(option.type(), optionPath);
            } else if (hasLegacyEditor(option)) {
                writePath(defaults_, optionPath,
                          normalizeDbusValue(option.defaultValue().variant()));
            }
        }
    }

    void buildForm()
    {
        while (auto *item = contentLayout_->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        widgets_.clear();
        keyListPaths_.clear();
        if (types_.isEmpty()) {
            showError(tr("This component does not expose configurable options."));
            return;
        }
        // Fcitx's first type is the root option group, matching ConfigWidget::configDialog.
        addGroup(types_.first().name(), QString(), contentLayout_);
        contentLayout_->addStretch(1);
        content_->adjustSize();
        // Match the legacy VerticalScrollArea: keep enough width for the form,
        // then let the dialog grow to its content and use vertical scrolling
        // only when the available screen height is insufficient.
        scroll_->setMinimumWidth(content_->minimumSizeHint().width() +
                                 scroll_->verticalScrollBar()->sizeHint().width());
        layout()->activate();
        adjustSize();
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QSize available = screen->availableGeometry().size() - QSize(40, 60);
            const QSize minimum(qMin(minimumWidth(), available.width()),
                                qMin(minimumHeight(), available.height()));
            resize(size().boundedTo(available).expandedTo(minimum));
        }
    }

    void addGroup(const QString &typeName, const QString &path, QVBoxLayout *target)
    {
        const auto *options = optionsFor(typeName);
        if (!options) return;
        auto *form = new QFormLayout;
        form->setContentsMargins(9, 9, 9, 9);
        // Match QFormLayout's legacy AllNonFixedFieldsGrow behavior: controls
        // such as QSpinBox should occupy the complete editor column, not just
        // their size hint (the narrower ExpandingFieldsGrow setting did that).
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        for (const auto &option : *options) {
            const QString optionPath = path.isEmpty() ? option.name() : path + '/' + option.name();
            QWidget *editor = createEditor(option, optionPath);
            if (editor) {
                if (option.type() == QLatin1String("Boolean"))
                    form->addRow(QString(), editor);
                else
                    form->addRow((option.description().isEmpty() ? option.name() : option.description()) + QLatin1Char(':'), editor);
                const QString tooltip = option.properties().value("Tooltip").toString();
                if (!tooltip.isEmpty()) editor->setToolTip(tooltip);
            } else if (optionsFor(option.type())) {
                auto *box = new QGroupBox(option.description(), content_);
                auto *layout = new QVBoxLayout(box);
                addGroup(option.type(), optionPath, layout);
                form->addRow(box);
            }
        }
        auto *container = new QWidget(content_);
        container->setLayout(form);
        target->addWidget(container);
    }

    QWidget *createEditor(const ConfigOption &option, const QString &path)
    {
        const QString type = option.type();
        const QVariant current = readPath(value_, path);
        QWidget *editor = nullptr;
        if (type == QLatin1String("Boolean")) {
            auto *check = new QCheckBox(option.description(), content_);
            check->setChecked(current.toString() == QLatin1String("True") || current.toBool());
            // The legacy OptionWidget serialized every control on save, even
            // when the user did not touch it. Keep the model in sync with the
            // displayed value so a missing/invalid D-Bus value is not omitted.
            writePath(value_, path, check->isChecked()
                                         ? QStringLiteral("True")
                                         : QStringLiteral("False"));
            connect(check, &QCheckBox::toggled, this, [this, path](bool value) {
                writePath(value_, path, value ? QStringLiteral("True") : QStringLiteral("False"));
            });
            editor = check;
        } else if (type == QLatin1String("Integer")) {
            auto *spin = new QSpinBox(content_);
            const auto props = option.properties();
            spin->setRange(props.value("IntMin", std::numeric_limits<int>::min()).toInt(),
                           props.value("IntMax", std::numeric_limits<int>::max()).toInt());
            spin->setValue(current.isValid()
                ? current.toInt() : option.defaultValue().variant().toInt());
            // QSpinBox may clamp an out-of-range value, and the legacy editor
            // always saved the value actually shown by the control.
            writePath(value_, path, QString::number(spin->value()));
            connect(spin, qOverload<int>(&QSpinBox::valueChanged), this,
                    [this, path](int value) { writePath(value_, path, QString::number(value)); });
            editor = spin;
        } else if (type == QLatin1String("Enum") ||
                   (type == QLatin1String("String") &&
                    option.properties().value("IsEnum").toString() == QLatin1String("True"))) {
            auto *host = new QWidget(content_);
            auto *row = new QHBoxLayout(host);
            row->setContentsMargins(0, 0, 0, 0);
            auto *combo = new QComboBox(host);
            const QVariantMap properties = option.properties();
            const QStringList enumValues = orderedPropertyValues(properties, QStringLiteral("Enum"));
            const QStringList enumLabels = orderedPropertyValues(properties, QStringLiteral("EnumI18n"));
            const QStringList subConfigPaths = orderedPropertyValues(properties, QStringLiteral("SubConfigPath"));
            for (qsizetype i = 0; i < enumValues.size(); ++i) {
                combo->addItem(i < enumLabels.size() && !enumLabels[i].isEmpty()
                                   ? enumLabels[i] : enumValues[i], enumValues[i]);
                combo->setItemData(i, i < subConfigPaths.size() ? subConfigPaths[i] : QString(), Qt::UserRole + 1);
            }
            int index = combo->findData(current);
            if (index < 0)
                index = combo->findData(option.defaultValue().variant().toString());
            if (index >= 0) combo->setCurrentIndex(index);
            // The old editor writes the selected enum value on every save;
            // this also applies the declared default when the stored value is
            // missing or no longer present in the enum choices.
            writePath(value_, path, combo->currentData().toString());
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, combo, path](int i) { if (i >= 0) writePath(value_, path, combo->itemData(i)); });
            row->addWidget(combo, 1);
            auto *configure = new QToolButton(host);
            configure->setIcon(QIcon::fromTheme(QStringLiteral("preferences-system-symbolic")));
            configure->setToolTip(tr("Configure"));
            configure->setVisible(!combo->currentData(Qt::UserRole + 1).toString().isEmpty());
            row->addWidget(configure);
            connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), configure,
                    [combo, configure](int i) { configure->setVisible(i >= 0 && !combo->itemData(i, Qt::UserRole + 1).toString().isEmpty()); });
            connect(configure, &QToolButton::clicked, this, [this, combo]() {
                const QString subPath = combo->currentData(Qt::UserRole + 1).toString();
                if (subPath.isEmpty()) return;
                fcitx5configtool::ConfigDialog subDialog(subPath, combo->currentText(), this);
                subDialog.exec();
            });
            editor = host;
        } else if (type == QLatin1String("List|Key")) {
            keyListPaths_.insert(path);
            editor = createListEditor(option, path, current);
        } else if (type == QLatin1String("Key")) {
            auto *key = new fcitx::FcitxQtKeySequenceWidget(content_);
            key->setClearButtonShown(false);
            key->setModifierlessAllowed(option.properties().value("AllowModifierLess").toString() == "True");
            key->setModifierOnlyAllowed(option.properties().value("AllowModifierOnly").toString() == "True");
            key->setKeySequence({fcitx::Key(current.toString().toUtf8().constData())});
            const auto initialKeys = key->keySequence();
            writePath(value_, path, initialKeys.isEmpty()
                                         ? QString()
                                         : QString::fromStdString(initialKeys.first().toString()));
            connect(key, &fcitx::FcitxQtKeySequenceWidget::keySequenceChanged, this,
                    [this, key, path](const auto &) {
                const auto keys = key->keySequence();
                writePath(value_, path, keys.isEmpty() ? QString() : QString::fromStdString(keys.first().toString()));
            });
            editor = key;
        } else if ((type == QLatin1String("String") &&
                    option.properties().value("Font").toString() == QLatin1String("True")) ||
                   type == QLatin1String("Font")) {
            editor = createFontEditor(path, current.toString(), option.defaultValue().variant().toString());
        } else if (type == QLatin1String("Color")) {
            editor = createColorEditor(path, current.toString(), option.defaultValue().variant().toString());
        } else if (type == QLatin1String("String") || type == QLatin1String("Font")) {
            auto *line = new QLineEdit(current.toString(), content_);
            // Like the legacy StringOptionWidget, serialize the displayed
            // empty string when the option is absent from the returned map.
            writePath(value_, path, line->text());
            connect(line, &QLineEdit::textEdited, this,
                    [this, path](const QString &value) { writePath(value_, path, value); });
            editor = line;
        } else if (type == QLatin1String("External")) {
            auto *button = new QToolButton(content_);
            button->setIcon(QIcon::fromTheme(QStringLiteral("preferences-system-symbolic")));
            button->setText(tr("Configure"));
            const QString command = option.properties().value("External").toString();
            const bool launchSubConfig = option.properties().value("LaunchSubConfig").toString() == QLatin1String("True");
            connect(button, &QToolButton::clicked, this, [this, command, launchSubConfig, option]() {
                if (launchSubConfig) {
                    fcitx5configtool::ConfigDialog subDialog(command, option.name(), this);
                    subDialog.exec();
                } else if (command.startsWith(QLatin1String("fcitx://config/addon/"))) {
                    launchAddonConfig(command);
                } else {
                    const QStringList args = QProcess::splitCommand(command);
                    if (!args.isEmpty()) QProcess::startDetached(args.first(), args.mid(1));
                }
            });
            editor = button;
        } else if (type.startsWith(QLatin1String("List|"))) {
            editor = createListEditor(option, path, current);
        }
        if (editor) widgets_.append(editor);
        return editor;
    }

    QString prettifyOption(const ConfigOption &option, const QVariant &value) const
    {
        const QString type = option.type();
        if (type == QLatin1String("Boolean"))
            return value.toString() == QLatin1String("True") ? tr("Yes") : tr("No");
        if (type == QLatin1String("Enum") ||
            (type == QLatin1String("String") && option.properties().value("IsEnum").toString() == QLatin1String("True"))) {
            const QStringList values = orderedPropertyValues(option.properties(), QStringLiteral("Enum"));
            const QStringList labels = orderedPropertyValues(option.properties(), QStringLiteral("EnumI18n"));
            const int index = values.indexOf(value.toString());
            return index >= 0 ? (index < labels.size() && !labels[index].isEmpty() ? labels[index] : values[index]) : QString();
        }
        if (type == QLatin1String("Key")) return value.toString();
        if (type.startsWith(QLatin1String("List|"))) {
            const QVariantMap map = value.toMap();
            QStringList entries;
            ConfigOption child = option;
            child.setType(type.mid(5));
            for (int i = 0; map.contains(QString::number(i)); ++i)
                entries << prettifyOption(child, map.value(QString::number(i)));
            return QStringLiteral("[%1]").arg(entries.join(QLatin1Char(' ')));
        }
        if (optionsFor(type)) {
            const QString displayName = option.properties().value("ListDisplayOption").toString();
            const ConfigOption *displayOption = findOption(type, displayName);
            if (displayOption)
                return prettifyOption(*displayOption, value.toMap().value(displayName));
            return {};
        }
        return value.toString();
    }

    ConfigOption listSubOption(const ConfigOption &option) const
    {
        ConfigOption child = option;
        child.setType(option.type().mid(5));
        QVariantMap properties = option.properties();
        const QVariant constrain = properties.value(QStringLiteral("ListConstrain"));
        const QVariantMap constraints = constrain.canConvert<QDBusArgument>() ? readMap(constrain) : constrain.toMap();
        for (auto it = constraints.cbegin(); it != constraints.cend(); ++it)
            properties.insert(it.key(), it.value());
        child.setProperties(properties);
        child.setDefaultValue(QDBusVariant());
        return child;
    }

    const ConfigOption *findOption(const QString &typeName, const QString &optionName) const
    {
        const auto *options = optionsFor(typeName);
        if (!options) return nullptr;
        for (const auto &option : *options)
            if (option.name() == optionName) return &option;
        return nullptr;
    }

    bool editListItem(const ConfigOption &option, QVariant &value)
    {
        const ConfigOption child = listSubOption(option);
        const QString subType = child.type();
        QVariantMap previousValue = value_;
        const QSet<QString> previousKeyListPaths = keyListPaths_;
        keyListPaths_.clear();
        value_.clear();
        writePath(value_, QStringLiteral("Value"), value);

        QDialog dialog(this);
        dialog.setWindowIcon(QIcon::fromTheme(QStringLiteral("fcitx")));
        dialog.setWindowTitle(option.description());
        auto *layout = new QVBoxLayout(&dialog);
        if (optionsFor(subType)) {
            addGroup(subType, QStringLiteral("Value"), layout);
        } else {
            auto *form = new QFormLayout;
            const QString editedType = subType == QLatin1String("String") &&
                    child.properties().value("Font").toString() == QLatin1String("True")
                ? QStringLiteral("Font")
                : subType == QLatin1String("String") &&
                    child.properties().value("IsEnum").toString() == QLatin1String("True")
                    ? QStringLiteral("Enum") : subType;
            ConfigOption editable = child;
            editable.setType(editedType);
            QWidget *widget = createEditor(editable, QStringLiteral("Value"));
            if (widget)
                form->addRow(option.description() + QLatin1Char(':'), widget);
            else {
                value_ = previousValue;
                keyListPaths_ = previousKeyListPaths;
                return false;
            }
            layout->addLayout(form);
        }

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                              Qt::Horizontal, &dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("&OK"));
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("&Cancel"));
        layout->addWidget(buttons);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        const bool accepted = dialog.exec() == QDialog::Accepted;
        if (accepted) value = readPath(value_, QStringLiteral("Value"));
        value_ = previousValue;
        keyListPaths_ = previousKeyListPaths;
        return accepted;
    }

    void setListValues(const QString &path, const QVariantList &values)
    {
        QVariantMap map = readPath(value_, path).toMap();
        for (auto it = map.begin(); it != map.end();) {
            bool ok = false;
            const int index = it.key().toInt(&ok);
            if (ok && QString::number(index) == it.key()) it = map.erase(it);
            else ++it;
        }
        for (qsizetype i = 0; i < values.size(); ++i)
            map.insert(QString::number(i), values.at(i));
        writePath(value_, path, map);
    }

    QWidget *createListEditor(const ConfigOption &option, const QString &path, const QVariant &value)
    {
        auto *host = new QWidget(content_);
        const ConfigOption child = listSubOption(option);
        QVariantList entries;
        const QVariantMap source = value.toMap();
        for (int i = 0; source.contains(QString::number(i)); ++i)
            entries.append(source.value(QString::number(i)));

        if (option.type() == QLatin1String("List|Key")) {
            auto *outer = new QHBoxLayout(host);
            outer->setContentsMargins(0, 0, 0, 0);
            outer->setSpacing(6);
            auto *rows = new QVBoxLayout;
            rows->setContentsMargins(0, 0, 0, 0);
            outer->addLayout(rows, 1);
            auto refresh = std::make_shared<std::function<void()>>();
            const std::weak_ptr<std::function<void()>> weakRefresh = refresh;
            *refresh = [this, rows, host, path, option, weakRefresh]() {
                while (auto *item = rows->takeAt(0)) {
                    if (item->widget()) item->widget()->deleteLater();
                    delete item;
                }
                QVariantList current;
                const QVariantMap map = readPath(value_, path).toMap();
                for (int i = 0; map.contains(QString::number(i)); ++i)
                    current.append(map.value(QString::number(i)));
                if (current.isEmpty()) current.append(QString());
                for (qsizetype i = 0; i < current.size(); ++i) {
                    auto *line = new QWidget(host);
                    auto *lineLayout = new QHBoxLayout(line);
                    lineLayout->setContentsMargins(0, 0, 0, 0);
                    auto *key = new fcitx::FcitxQtKeySequenceWidget(line);
                    const QVariantMap properties = option.properties();
                    const QVariant listConstrain = properties.value("ListConstrain");
                    const QVariantMap constraints = listConstrain.canConvert<QDBusArgument>() ? readMap(listConstrain) : listConstrain.toMap();
                    key->setModifierlessAllowed(constraints.value("AllowModifierLess").toString() == "True");
                    key->setModifierOnlyAllowed(constraints.value("AllowModifierOnly").toString() == "True");
                    key->setClearButtonShown(false);
                    key->setKeySequence({fcitx::Key(current[i].toString().toUtf8().constData())});
                    lineLayout->addWidget(key, 1);
                    connect(key, &fcitx::FcitxQtKeySequenceWidget::keySequenceChanged, this,
                            [this, key, path, i](const auto &) {
                        QVariantList edited;
                        const QVariantMap map = readPath(value_, path).toMap();
                        for (int k = 0; map.contains(QString::number(k)); ++k)
                            edited << map.value(QString::number(k));
                        while (edited.size() <= i) edited << QString();
                        const auto sequence = key->keySequence();
                        edited[i] = sequence.isEmpty() ? QString() : QString::fromStdString(sequence.first().toString());
                        setListValues(path, edited);
                    });
                    auto *remove = new QToolButton(line);
                    remove->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
                    remove->setIcon(QIcon::fromTheme(QStringLiteral("list-remove-symbolic"),
                                                     style()->standardIcon(QStyle::SP_TrashIcon)));
                    remove->setText(tr("Remove"));
                    remove->setToolButtonStyle(Qt::ToolButtonIconOnly);
                    remove->setToolTip(tr("Remove"));
                    const auto updateRemove = [key, remove, count = current.size()] {
                        const auto sequence = key->keySequence();
                        remove->setVisible(count > 1 ||
                                           (!sequence.isEmpty() && sequence.first().isValid()));
                    };
                    updateRemove();
                    connect(key, &fcitx::FcitxQtKeySequenceWidget::keySequenceChanged,
                            remove, [updateRemove](const auto &) { updateRemove(); });
                    lineLayout->addWidget(remove);
                    connect(remove, &QToolButton::clicked, this, [this, path, i, weakRefresh]() {
                        QVariantList edited;
                        const QVariantMap map = readPath(value_, path).toMap();
                        for (int k = 0; map.contains(QString::number(k)); ++k)
                            edited << map.value(QString::number(k));
                        if (i < edited.size()) edited.removeAt(i);
                        setListValues(path, edited);
                        if (const auto update = weakRefresh.lock())
                            (*update)();
                    });
                    rows->addWidget(line);
                }
            };
            (*refresh)();
            auto *buttonColumn = new QVBoxLayout;
            buttonColumn->setContentsMargins(0, 0, 0, 0);
            auto *add = new QToolButton(host);
            add->setAutoRaise(true);
            add->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            add->setIcon(QIcon::fromTheme(QStringLiteral("list-add-symbolic"),
                                          style()->standardIcon(QStyle::SP_FileDialogNewFolder)));
            add->setText(tr("Add"));
            add->setToolButtonStyle(Qt::ToolButtonIconOnly);
            add->setToolTip(tr("Add"));
            buttonColumn->addWidget(add, 0, Qt::AlignTop);
            buttonColumn->addStretch(1);
            outer->addLayout(buttonColumn);
            connect(add, &QToolButton::clicked, host, [this, path, refresh]() {
                QVariantList edited;
                const QVariantMap map = readPath(value_, path).toMap();
                for (int k = 0; map.contains(QString::number(k)); ++k) edited << map.value(QString::number(k));
                edited << QString();
                setListValues(path, edited);
                (*refresh)();
            });
            return host;
        }

        auto *outer = new QHBoxLayout(host);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(6);
        auto *list = new QListWidget(host);
        auto display = [this, child](const QVariant &entry) {
            return prettifyOption(child, entry);
        };
        auto populate = [list, display](const QVariantList &values) {
            list->clear();
            for (const auto &entry : values) list->addItem(display(entry));
        };
        populate(entries);
        outer->addWidget(list, 1);
        auto *actions = new QVBoxLayout;
        actions->setContentsMargins(0, 0, 0, 0);
        auto makeAction = [host, actions](const QString &icon, const QString &text) {
            auto *button = new QToolButton(host);
            button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
            button->setIcon(QIcon::fromTheme(icon));
            button->setText(text);
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            button->setToolTip(text);
            actions->addWidget(button);
            return button;
        };
        auto *add = makeAction(QStringLiteral("list-add-symbolic"), tr("Add"));
        auto *edit = makeAction(QStringLiteral("document-edit-symbolic"), tr("Edit"));
        auto *up = makeAction(QStringLiteral("go-up-symbolic"), tr("Move Up"));
        auto *down = makeAction(QStringLiteral("go-down-symbolic"), tr("Move Down"));
        auto *remove = makeAction(QStringLiteral("list-remove-symbolic"), tr("Remove"));
        actions->addStretch(1);
        outer->addLayout(actions);
        auto refresh = [this, path, list, populate]() {
            QVariantList current;
            const QVariantMap map = readPath(value_, path).toMap();
            for (int i = 0; map.contains(QString::number(i)); ++i) current << map.value(QString::number(i));
            populate(current);
        };
        auto defaultEntry = [child]() -> QVariant {
            if (child.type() == QLatin1String("Boolean")) return QStringLiteral("False");
            if (child.type() == QLatin1String("Integer")) return QStringLiteral("0");
            if (child.type() == QLatin1String("Enum")) return QString();
            return QString();
        };
        auto editRow = [this, option, path, list, refresh, defaultEntry](bool adding) mutable {
            const int row = adding ? -1 : list->currentRow();
            if (!adding && row < 0) return;
            QVariantList current;
            const QVariantMap map = readPath(value_, path).toMap();
            for (int i = 0; map.contains(QString::number(i)); ++i) current << map.value(QString::number(i));
            QVariant entry = adding ? defaultEntry() : current.value(row);
            if (!editListItem(option, entry)) return;
            if (adding) current.append(entry); else current[row] = entry;
            setListValues(path, current); refresh();
            list->setCurrentRow(adding ? current.size() - 1 : row);
        };
        connect(add, &QToolButton::clicked, this, [editRow]() mutable { editRow(true); });
        connect(edit, &QToolButton::clicked, this, [editRow]() mutable { editRow(false); });
        connect(remove, &QToolButton::clicked, this, [this, path, list, refresh]() mutable {
            const int row = list->currentRow(); if (row < 0) return;
            QVariantList current; const QVariantMap map = readPath(value_, path).toMap();
            for (int i = 0; map.contains(QString::number(i)); ++i) current << map.value(QString::number(i));
            current.removeAt(row); setListValues(path, current); refresh();
            if (!current.isEmpty()) list->setCurrentRow(qMin(row, current.size() - 1));
        });
        auto move = [this, path, list, refresh](int delta) mutable {
            const int row = list->currentRow();
            QVariantList current; const QVariantMap map = readPath(value_, path).toMap();
            for (int i = 0; map.contains(QString::number(i)); ++i) current << map.value(QString::number(i));
            const int target = row + delta; if (row < 0 || target < 0 || target >= current.size()) return;
            current.move(row, target); setListValues(path, current); refresh(); list->setCurrentRow(target);
        };
        connect(up, &QToolButton::clicked, this, [move]() mutable { move(-1); });
        connect(down, &QToolButton::clicked, this, [move]() mutable { move(1); });
        auto updateButtons = [list, edit, remove, up, down]() {
            const int row = list->currentRow(); const int count = list->count();
            edit->setEnabled(row >= 0); remove->setEnabled(row >= 0);
            up->setEnabled(row > 0); down->setEnabled(row >= 0 && row + 1 < count);
        };
        connect(list, &QListWidget::currentRowChanged, this, [updateButtons](int) { updateButtons(); });
        connect(list, &QListWidget::itemDoubleClicked, this, [editRow](QListWidgetItem *) mutable { editRow(false); });
        updateButtons();
        return host;
    }

    void restoreDefaults()
    {
        value_ = defaults_;
        buildForm();
    }

    void save()
    {
        if (!controller_ || !configLoaded_) return;
        QVariantMap normalized = value_;
        for (const auto &path : keyListPaths_) {
            QVariantMap keyMap = readPath(normalized, path).toMap();
            QVariantMap compacted;
            QList<fcitx::Key> seen;
            int output = 0;
            for (int i = 0; keyMap.contains(QString::number(i)); ++i) {
                const QString raw = keyMap.value(QString::number(i)).toString();
                const fcitx::Key key(raw.toUtf8().constData());
                if (!key.isValid() || seen.contains(key)) continue;
                seen.append(key);
                compacted.insert(QString::number(output++), raw);
            }
            writePath(normalized, path, compacted);
        }
        auto *watcher = new QDBusPendingCallWatcher(controller_->SetConfig(uri_, QDBusVariant(normalized)), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
            const bool ok = !watcher->isError();
            if (!ok) QMessageBox::warning(this, title_, watcher->error().message());
            watcher->deleteLater();
            if (ok) accept();
        });
    }

    QStringList orderedPropertyValues(const QVariantMap &properties, const QString &property) const
    {
        const QVariant value = properties.value(property);
        QVariantMap map = value.toMap();
        if (map.isEmpty() && value.canConvert<QDBusArgument>())
            map = readMap(value);
        QStringList result;
        for (int i = 0; map.contains(QString::number(i)); ++i)
            result.append(map.value(QString::number(i)).toString());
        if (result.isEmpty()) {
            const auto list = value.toList();
            for (const auto &entry : list) result.append(entry.toString());
        }
        return result;
    }

    QFont parseFcitxFont(const QString &text) const
    {
        QStringList tokens = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        int size = 9;
        bool ok = false;
        if (!tokens.isEmpty()) {
            const int parsed = tokens.last().toInt(&ok);
            if (ok) { if (parsed > 0) size = parsed; tokens.removeLast(); }
        }
        QFont::Weight weight = QFont::Normal;
        QFont::Style style = QFont::StyleNormal;
        const QMap<QString, QFont::Weight> weights{
            {"Thin", QFont::Thin}, {"Ultra-Light", QFont::Thin}, {"Extra-Light", QFont::ExtraLight},
            {"Light", QFont::Light}, {"Semi-Light", QFont::Light}, {"Demi-Light", QFont::Light},
            {"Book", QFont::Light}, {"Regular", QFont::Normal}, {"Medium", QFont::Medium},
            {"Semi-Bold", QFont::Medium}, {"Demi-Bold", QFont::DemiBold}, {"Bold", QFont::Bold},
            {"Ultra-Bold", QFont::Bold}, {"Extra-Bold", QFont::ExtraBold}, {"Black", QFont::Black},
            {"Ultra-Black", QFont::Black}, {"Extra-Black", QFont::Black}};
        while (!tokens.isEmpty()) {
            const QString token = tokens.last();
            if (weights.contains(token)) { weight = weights.value(token); tokens.removeLast(); }
            else if (token == QLatin1String("Italic")) { style = QFont::StyleItalic; tokens.removeLast(); }
            else if (token == QLatin1String("Oblique")) { style = QFont::StyleOblique; tokens.removeLast(); }
            else break;
        }
        // Match configlib/font.cpp: the historical parser treats
        // "Ultra-Light" as QFont::Thin (not ExtraLight).
        QFont font(tokens.join(QLatin1Char(' ')));
        font.setPointSize(size);
        font.setWeight(weight);
        font.setStyle(style);
        return font;
    }

    QString formatFcitxFont(const QFont &font) const
    {
        QStringList styles;
        if (font.style() == QFont::StyleItalic) styles << QStringLiteral("Italic");
        else if (font.style() == QFont::StyleOblique) styles << QStringLiteral("Oblique");
        switch (font.weight()) {
        case QFont::Thin: styles << QStringLiteral("Thin"); break;
        case QFont::ExtraLight: styles << QStringLiteral("Extra-Light"); break;
        case QFont::Light: styles << QStringLiteral("Light"); break;
        case QFont::Medium: styles << QStringLiteral("Medium"); break;
        case QFont::DemiBold: styles << QStringLiteral("Demi-Bold"); break;
        case QFont::Bold: styles << QStringLiteral("Bold"); break;
        case QFont::ExtraBold: styles << QStringLiteral("Extra-Bold"); break;
        case QFont::Black: styles << QStringLiteral("Black"); break;
        default: break;
        }
        const QString suffix = styles.join(QLatin1Char(' '));
        return QStringLiteral("%1%2%3 %4").arg(font.family(), suffix.isEmpty() ? QString() : QStringLiteral(" "),
                                                  suffix, QString::number(font.pointSize()));
    }

    QWidget *createFontEditor(const QString &path, const QString &current, const QString &defaultValue)
    {
        auto *host = new QWidget(content_);
        auto *row = new QHBoxLayout(host);
        row->setContentsMargins(0, 0, 0, 0);
        const QFont initialFont = parseFcitxFont(current);
        const QString initialValue = formatFcitxFont(initialFont);
        // The old FontOptionWidget always serialized its parsed font value,
        // even when the user did not open the font chooser.
        writePath(value_, path, initialValue);
        auto *preview = new QLabel(initialValue, host);
        preview->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
        preview->setAlignment(Qt::AlignCenter);
        preview->setFont(initialFont);
        row->addWidget(preview, 1);
        auto *button = new QPushButton(tr("Select Font..."), host);
        row->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, path, preview, defaultValue]() {
            QFont font = parseFcitxFont(readPath(value_, path).toString());
            if (font.family().isEmpty()) font = parseFcitxFont(defaultValue);
            bool ok = false;
            const QFont selected = QFontDialog::getFont(&ok, font, this, tr("Select Font"));
            if (!ok) return;
            const QString serialized = formatFcitxFont(selected);
            writePath(value_, path, serialized);
            preview->setText(serialized);
            preview->setFont(parseFcitxFont(serialized));
        });
        return host;
    }

    QWidget *createColorEditor(const QString &path, const QString &current, const QString &defaultValue)
    {
        auto parseColor = [](const QString &text, const QString &fallback) {
            fcitx::Color color;
            try {
                color.setFromString(text.toStdString());
            } catch (const fcitx::ColorParseException &) {
                try {
                    color.setFromString(fallback.toStdString());
                } catch (const fcitx::ColorParseException &) {
                    // Keep fcitx::Color's default value, matching the legacy
                    // ColorOptionWidget fallback if both values are invalid.
                }
            }
            return color;
        };
        const auto toQColor = [](const fcitx::Color &color) {
            QColor result;
            result.setRedF(color.redF());
            result.setGreenF(color.greenF());
            result.setBlueF(color.blueF());
            result.setAlphaF(color.alphaF());
            return result;
        };
        const fcitx::Color initialColor = parseColor(current, defaultValue);
        const QColor initial = toQColor(initialColor);
        auto *button = new QPushButton(content_);
        button->setText(initial.name(QColor::HexArgb));
        button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; }")
                                  .arg(initial.name(QColor::HexArgb)));
        // The old KColorButton path parsed the current value (or default) and
        // always wrote it back in Fcitx's canonical #rrggbbaa format.
        writePath(value_, path, QString::fromStdString(initialColor.toString()));
        connect(button, &QPushButton::clicked, this,
                [this, path, button, toQColor, parseColor, defaultValue]() {
            QColorDialog dialog(this);
            dialog.setOption(QColorDialog::ShowAlphaChannel, true);
            dialog.setCurrentColor(toQColor(parseColor(
                readPath(value_, path).toString(), defaultValue)));
            if (dialog.exec() != QDialog::Accepted) return;
            const QColor selected = dialog.currentColor();
            fcitx::Color color;
            color.setRedF(selected.redF());
            color.setGreenF(selected.greenF());
            color.setBlueF(selected.blueF());
            color.setAlphaF(selected.alphaF());
            writePath(value_, path, QString::fromStdString(color.toString()));
            button->setText(selected.name(QColor::HexArgb));
            button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; }")
                                      .arg(selected.name(QColor::HexArgb)));
        });
        return button;
    }

    QString uri_, title_;
    fcitx::FcitxQtControllerProxy *controller_ { nullptr };
    bool configLoaded_ { false };
    ConfigTypes types_;
    QVariantMap value_;
    QVariantMap defaults_;
    QScrollArea *scroll_ { nullptr };
    QWidget *content_ { nullptr };
    QVBoxLayout *contentLayout_ { nullptr };
    TranslatedDialogButtonBox *buttons_ { nullptr };
    QList<QWidget *> widgets_;
    QSet<QString> keyListPaths_;
};
} // namespace

namespace fcitx5configtool {

class ConfigDialog::Impl
{
public:
    Impl(const QString &uri, const QString &title, QWidget *parent)
        : dialog(uri, title, parent)
    {
    }
    ConfigDialogImpl dialog;
};

ConfigDialog::ConfigDialog(const QString &uri, const QString &title, QWidget *parent)
    : d(std::make_unique<Impl>(uri, title, parent))
{
}

ConfigDialog::~ConfigDialog() = default;

void ConfigDialog::show()
{
    d->dialog.show();
}

int ConfigDialog::exec()
{
    return d->dialog.exec();
}

int runConfigDialog(const QString &uri, const QString &title)
{
    ConfigDialog dialog(uri, title);
    dialog.show();
    // Run the application's main loop rather than a nested QDialog::exec loop.
    // Closing the sole top-level window then terminates the helper process.
    return QCoreApplication::exec();
}

} // namespace fcitx5configtool

#include "configdialog.moc"
