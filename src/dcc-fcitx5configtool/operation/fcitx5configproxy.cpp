// SPDX-FileCopyrightText: 2024 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fcitx5configproxy.h"
#include "private/fcitx5configproxy_p.h"

#include "fcitx5connection.h"
#include "configvariantutil.h"
#include "fcitx5font.h"

#include <QDBusPendingCallWatcher>
#include <QLoggingCategory>

#include <algorithm>
#include <limits>

Q_LOGGING_CATEGORY(proxy, "fcitx5.configtool.proxy")

using namespace deepin::fcitx5configtool;


Fcitx5ConfigProxyPrivate::Fcitx5ConfigProxyPrivate(Fcitx5ConfigProxy *parent,
                                                 Fcitx5Connection *dbus,
                                                 const QString &path)
    : q(parent), connection_(dbus), path(path)
{
    qCDebug(proxy) << "Entering Fcitx5ConfigProxyPrivate constructor for path:" << path;
    timer = new QTimer(q);
    timer->setInterval(1000);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, q, &Fcitx5ConfigProxy::save);
    qCDebug(proxy) << "Exiting Fcitx5ConfigProxyPrivate constructor";
}

QStringList Fcitx5ConfigProxyPrivate::formatKey(const QString &shortcut) {
    qCDebug(proxy) << "Formatting key from shortcut:" << shortcut;
    QStringList list;
    for (const auto &key : shortcut.split("+")) {
        if (key.trimmed().toLower() == "control")
            list << "Ctrl";
        else if (key.trimmed().toLower() == "super")
            list << "Meta";
        else if (key.trimmed().toLower() == "backspace")
            list << "Backspace";
        else if (key.trimmed().toLower() == "space")
            list << "Space";
        else
            list << key.trimmed();
    }
    // Remove the present side variant (left takes priority). When the shortcut
    // also carries Meta, surface Meta at the front so it reads "Meta+...+key".
    auto removeSide = [&list](const QString &base) {
        const QString left = base + "_L";
        const QString right = base + "_R";
        if (list.contains(left)) {
            list.removeAll(left);
        } else if (list.contains(right)) {
            list.removeAll(right);
        } else {
            return;
        }
        if (list.contains("Meta")) {
            list.removeAll("Meta");
            list.prepend("Meta");
        }
    };
    if (list.size() == 3 && list.contains("Ctrl") && list.contains("Meta")) {
        removeSide("Control");
    } else if (list.size() == 3 && list.contains("Shift") && list.contains("Meta")) {
        removeSide("Shift");
    } else if (list.size() == 3 && list.contains("Alt") && list.contains("Meta")) {
        removeSide("Alt");
    } else if (list.size() == 3) {
        removeSide("Control");
        removeSide("Shift");
        removeSide("Alt");
    } else if (list.size() == 2 && list.contains("Ctrl")) {
        removeSide("Control");
    } else if (list.size() == 2 && list.contains("Shift")) {
        removeSide("Shift");
    } else if (list.size() == 2 && list.contains("Alt")) {
        removeSide("Alt");
    }
    qCDebug(proxy) << "Formatted key list:" << list;
    return list;
}

QString Fcitx5ConfigProxyPrivate::formatKeys(const QStringList &keys) {
    qCDebug(proxy) << "Formatting keys from list:" << keys;
    QStringList list;
    for (const auto &key : keys) {
        if (key.trimmed().toLower() == "ctrl")
            list << "Control";
        else if (key.trimmed().toLower() == "meta")
            list << "Super";
        else if (key.trimmed().toLower() == "backspace")
            list << "BackSpace";
        else if (key.trimmed().toLower() == "space")
            list << "space";
        else
            list << key.trimmed();
    }
    // size==2 with Super: normalize to "<Modifier>+Super+<_L>" order regardless
    // of input order, then append the left side variant. size==1 has no Super,
    // just append the left side variant.
    auto appendLeftSide = [&list](const QString &base) {
        if (list.contains("Super")) {
            list.clear();
            list << base << "Super";
        }
        list.append(base + "_L");
    };
    if (list.size() == 2 && list.contains("Shift") && list.contains("Super")) {
        appendLeftSide("Shift");
    } else if (list.size() == 2 && list.contains("Control") && list.contains("Super")) {
        appendLeftSide("Control");
    } else if (list.size() == 2 && list.contains("Alt") && list.contains("Super")) {
        appendLeftSide("Alt");
    } else if (list.size() == 2 && list.contains("Control") && list.contains("Shift")) {
        appendLeftSide("Control");
    } else if (list.size() == 2 && list.contains("Control") && list.contains("Alt")) {
        appendLeftSide("Control");
    } else if (list.size() == 2 && list.contains("Shift") && list.contains("Alt")) {
        appendLeftSide("Shift");
    } else if (list.size() == 1 && list.contains("Shift")) {
        appendLeftSide("Shift");
    } else if (list.size() == 1 && list.contains("Control")) {
        appendLeftSide("Control");
    } else if (list.size() == 1 && list.contains("Alt")) {
        appendLeftSide("Alt");
    }

    return list.join("+");
}

QVariant Fcitx5ConfigProxyPrivate::readDBusValue(const QVariant &value) {
    if (value.canConvert<QDBusArgument>()) {
        auto argument = qvariant_cast<QDBusArgument>(value);
        QVariantMap map;
        argument >> map;

        QVariantMap resultMap;
        for (auto iter = map.begin(); iter != map.end(); ++iter) {
            resultMap[iter.key()] = readDBusValue(iter.value());
        }
        return resultMap;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (value.typeId() == QMetaType::QVariantMap) {
#else
    if (value.type() == QVariant::Map) {
#endif
        QVariantMap resultMap;
        const auto map = value.toMap();
        for (auto iter = map.begin(); iter != map.end(); ++iter) {
            resultMap[iter.key()] = readDBusValue(iter.value());
        }
        return resultMap;
    }

    return value;
}

bool Fcitx5ConfigProxy::saveTriggered() const
{
    return m_saveTriggered;
}

Fcitx5ConfigProxy::Fcitx5ConfigProxy(Fcitx5Connection *dbus, const QString &path, QObject *parent)
    : QObject(parent), d(new Fcitx5ConfigProxyPrivate(this, dbus, path))
{
    qCDebug(proxy) << "Entering Fcitx5ConfigProxy constructor for path:" << path;
}

Fcitx5ConfigProxy::~Fcitx5ConfigProxy() = default;

void Fcitx5ConfigProxy::clear()
{
    qCDebug(proxy) << "Entering clear";
    d->configValue.clear();
    d->configTypes.clear();
    Q_EMIT requestConfigFinished();
    qCDebug(proxy) << "Exiting clear";
}

QVariantList Fcitx5ConfigProxy::globalConfigTypes() const
{
    qCDebug(proxy) << "Entering globalConfigTypes";
    QVariantList list;
    for (const auto &type : d->configTypes) {
        if (type.name() == "GlobalConfig") {
            for (const auto &option : type.options()) {
                QVariantMap item;
                item["name"] = option.name();
                item["description"] = option.description();
                list.append(item);
            }
            break;
        }
    }
    qCDebug(proxy) << "Exiting globalConfigTypes with" << list.size() << "items";
    return list;
}

static QVariantMap extractOptionProperties(const fcitx::FcitxQtConfigOption &option,
                                           const QVariant &currentValue,
                                           Fcitx5ConfigProxyPrivate *d);

QVariantList Fcitx5ConfigProxy::globalConfigOptions(const QString &type, bool all) const
{
    qCDebug(proxy) << "Entering globalConfigOptions for type" << type << "all:" << all;
    QVariantList list;
    QString currentType = type+"$"+type+"Config";
    for (const auto &configType : d->configTypes) {
        if (configType.name() != currentType)
            continue;
        for (const auto &option : configType.options()) {
            // Don't display TriggerKeys and EnumerateForwardKeys
            if (!all && (option.name() == "TriggerKeys" || option.name() == "EnumerateForwardKeys")) {
                continue;
            }

            QVariantMap item;
            item["name"] = option.name();
            item["type"] = option.type();
            item["description"] = option.description();
            auto variant = value(type+"/"+option.name());
            item["value"] = extractOptionProperties(option, variant, d).value("value");
            if (option.type() == QLatin1String("List|Key")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                const bool isMap = variant.typeId() == QMetaType::QVariantMap;
#else
                const bool isMap = variant.type() == QVariant::Map;
#endif
                if (isMap) {
                    // Preserve the original GlobalConfig page projection:
                    // it showed only the first configured shortcut, not all
                    // key bindings. The full raw list remains in configValue.
                    const QVariantMap keyMap = variant.toMap();
                    if (keyMap.contains(QStringLiteral("0")))
                        item["value"] = d->formatKey(keyMap.value(QStringLiteral("0")).toString());
                    else
                        item.remove("value");
                } else {
                    item["value"] = variant;
                }
            }

            QVariantMap properties = option.properties();
            if (!properties.isEmpty()) {
                auto iterator = properties.begin();
                while (iterator != properties.constEnd()) {
                    if (iterator.key() == "Enum") {
                        auto argument = qvariant_cast<QDBusArgument>(iterator.value());
                        QVariantMap map;
                        argument >> map;
                        QVariantList enumStrings = map.values().toList();
                        if (!enumStrings.isEmpty()) {
                            item["properties"] = enumStrings;
                        }
                        break;
                    }
                    ++iterator;
                }
                iterator = properties.begin();
                while (iterator != properties.constEnd()) {
                    if (iterator.key() == "EnumI18n") {
                        auto argument = qvariant_cast<QDBusArgument>(iterator.value());
                        QVariantMap map;
                        argument >> map;
                        QVariantList enumStrings = map.values().toList();
                        if (!enumStrings.isEmpty()) {
                            item["propertiesI18n"] = enumStrings;
                        }
                        break;
                    }
                    ++iterator;
                }
                if (option.type() == "Integer") {
                    bool ok = false;
                    int maxVal = properties.contains("IntMax") ? properties["IntMax"].toInt(&ok) : 9999;
                    item["intMax"] = ok ? maxVal : 9999;
                    int minVal = properties.contains("IntMin") ? properties["IntMin"].toInt(&ok) : 0;
                    item["intMin"] = ok ? minVal : 0;
                }
            }
            list.append(item);
        }
        break;
    }
    qCDebug(proxy) << "Exiting globalConfigOptions with" << list.size() << "items";
    return list;
}

QVariant Fcitx5ConfigProxy::globalConfigOption(const QString &type, const QString &optionName) const
{
    qCDebug(proxy) << "Entering globalConfigOption for type" << type << "option:" << optionName;
    QVariantMap item;
    QString currentType = type+"$"+type+"Config";
    for (const auto &configType : d->configTypes) {
        if (configType.name() != currentType)
            continue;
        for (const auto &option : configType.options()) {
            // Don't display TriggerKeys and EnumerateForwardKeys
            if (option.name() != optionName) {
                continue;
            }

            item["name"] = option.name();
            item["type"] = option.type();
            item["description"] = option.description();
            auto variant = value(type+"/"+option.name());
            item["value"] = extractOptionProperties(option, variant, d).value("value");
            if (option.type() == QLatin1String("List|Key") &&
                (option.name() == QLatin1String("TriggerKeys") ||
                 option.name() == QLatin1String("EnumerateForwardKeys"))) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                const bool isMap = variant.typeId() == QMetaType::QVariantMap;
#else
                const bool isMap = variant.type() == QVariant::Map;
#endif
                if (isMap) {
                    // Preserve the pre-migration ShortcutsModule contract: its
                    // existing parser consumes a flat key sequence for the first
                    // binding. The complete list stays untouched in configValue
                    // and is still written back only through the existing paths.
                    const QVariant projection = legacyShortcutProjection(item.value("value"));
                    if (projection.isValid())
                        item["value"] = projection;
                    else
                        item.remove("value");
                } else {
                    item["value"] = variant;
                }
            }

            QVariantMap properties = option.properties();
            if (!properties.isEmpty()) {
                auto iterator = properties.begin();
                while (iterator != properties.constEnd()) {
                    if (iterator.key() == "Enum") {
                        auto argument = qvariant_cast<QDBusArgument>(iterator.value());
                        QVariantMap map;
                        argument >> map;
                        QVariantList enumStrings = map.values().toList();
                        if (!enumStrings.isEmpty()) {
                            item["properties"] = enumStrings;
                        }
                        break;
                    }
                    ++iterator;
                }
                iterator = properties.begin();
                while (iterator != properties.constEnd()) {
                    if (iterator.key() == "EnumI18n") {
                        auto argument = qvariant_cast<QDBusArgument>(iterator.value());
                        QVariantMap map;
                        argument >> map;
                        QVariantList enumStrings = map.values().toList();
                        if (!enumStrings.isEmpty()) {
                            item["propertiesI18n"] = enumStrings;
                        }
                        break;
                    }
                    ++iterator;
                }
            }
            break;
        }
        break;
    }
    qCDebug(proxy) << "Exiting globalConfigOption with item" << item;
    return item;
}

void Fcitx5ConfigProxy::restoreDefault(const QString &type)
{
    qCDebug(proxy) << "Entering restoreDefault for type" << type;
    QString currentType = type+"$"+type+"Config";
    for (const auto &configType : d->configTypes) {
        if (configType.name() != currentType)
            continue;
        for (const auto &option : configType.options()) {
            auto defaultValue = option.defaultValue();
            setValue(type+"/"+option.name(), d->readDBusValue(defaultValue.variant()));
        }
        break;
    }
    qCDebug(proxy) << "Exiting restoreDefault";
}


QVariantList Fcitx5ConfigProxy::configTypes() const
{
    qCDebug(proxy) << "Entering configTypes";
    QVariantList list;
    for (const auto &type : d->configTypes) {
        QVariantMap item;
        item["name"] = type.name();
        list.append(item);
    }
    qCDebug(proxy) << "Exiting configTypes with" << list.size() << "items";
    return list;
}

static QVariantMap extractOptionProperties(const fcitx::FcitxQtConfigOption &option,
                                           const QVariant &currentValue,
                                           Fcitx5ConfigProxyPrivate *d)
{
    QVariantMap item;
    item["name"] = option.name();
    item["type"] = option.type();
    item["rawType"] = option.type();
    item["description"] = option.description();
    item["defaultValue"] = d->readDBusValue(option.defaultValue().variant());

    // Resolve current value — distinguish key, key-list, and regular list
    // by the option type so all elements, indices, and types are preserved.
    const QString &optType = option.type();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (currentValue.typeId() == QMetaType::QVariantMap) {
#else
    if (currentValue.type() == QVariant::Map) {
#endif
        QVariantMap map = currentValue.toMap();
        if (optType == QLatin1String("Key")) {
            // Keep a stable UI representation; the writer converts it back
            // to Fcitx5's scalar string representation.
            const QString key = map.contains("0") ? map.value("0").toString()
                                                    : currentValue.toString();
            item["value"] = key.isEmpty() ? QStringList() : d->formatKey(key);
        } else if (optType == QLatin1String("List|Key")) {
            // Key-list: collect all indexed entries, format each as a key list,
            // preserving each shortcut as a separate element
            QVariantList formattedKeyList;
            for (int k = 0; map.contains(QString::number(k)); ++k) {
                const QString rawKey = map.value(QString::number(k)).toString();
                // Legacy KeyListWidget kept present-but-empty entries as blank
                // capture rows and stopped only when the numeric key was
                // missing. Preserve those row positions for display.
                // formatKey("") in the old proxy returned a one-element
                // QStringList containing an empty string; the legacy shortcut
                // combo interpreted that as the explicit None selection.
                formattedKeyList.append(d->formatKey(rawKey));
            }
            item["value"] = formattedKeyList;
        } else {
            // Regular list or unknown map: preserve all elements as a list
            QVariantList allElements;
            for (int k = 0; map.contains(QString::number(k)); ++k) {
                allElements.append(map.value(QString::number(k)));
            }
            if (allElements.isEmpty()) {
                item["value"] = currentValue;
            } else {
                item["value"] = allElements;
            }
        }
    } else if (optType == QLatin1String("Key")) {
        const QString rawKey = currentValue.toString();
        item["value"] = rawKey.isEmpty() ? QStringList() : d->formatKey(rawKey);
    } else {
        item["value"] = currentValue;
    }

    // Extract all relevant properties
    QVariantMap properties = option.properties();
    QVariantMap editorProperties = properties;
    if (option.type().startsWith(QLatin1String("List|"))) {
        item["subOptionType"] = option.type().mid(5);
        const QVariantMap constraints =
            d->readDBusValue(properties.value("ListConstrain")).toMap();
        for (auto it = constraints.constBegin(); it != constraints.constEnd(); ++it) {
            editorProperties.insert(it.key(), it.value());
        }
        QString editorType = option.type().mid(5);
        if (editorType == QLatin1String("String")) {
            // Match legacy OptionWidget::addWidget: String sub-options honor
            // Font and IsEnum hints, but a Color hint alone did not change the
            // old String editor. List|Color remains a native Color type.
            if (editorProperties.value("Font").toString() == QLatin1String("True"))
                editorType = QStringLiteral("Font");
            else if (editorProperties.value("IsEnum").toString() == QLatin1String("True"))
                editorType = QStringLiteral("Enum");
        }
        item["subOptionEditorType"] = editorType;
        if (properties.contains("ListDisplayOption")) {
            item["listDisplayOption"] = properties.value("ListDisplayOption").toString();
        }
    }
    if (!properties.isEmpty()) {
        // Enum / EnumI18n and enum sub-config paths. For List|Enum options the
        // values are carried in ListConstrain, so read from editorProperties.
        const auto indexedPropertyValues = [d, &editorProperties](const QString &name) {
            const QVariantMap entries = d->readDBusValue(editorProperties.value(name)).toMap();
            QVariantList values;
            for (int i = 0; entries.contains(QString::number(i)); ++i) {
                values.append(entries.value(QString::number(i)));
            }
            return values;
        };
        const QVariantList enumValues = indexedPropertyValues(QStringLiteral("Enum"));
        const QVariantList rawEnumLabels = indexedPropertyValues(QStringLiteral("EnumI18n"));
        const QVariantList enumSubConfigPaths = indexedPropertyValues(QStringLiteral("SubConfigPath"));
        QVariantList enumLabels;
        enumLabels.reserve(enumValues.size());
        for (qsizetype i = 0; i < enumValues.size(); ++i) {
            const QString label = i < rawEnumLabels.size()
                ? rawEnumLabels.at(i).toString() : QString();
            // The old EnumOptionWidget fell back to the enum value whenever
            // the corresponding EnumI18n entry was missing or empty.
            enumLabels.append(label.isEmpty() ? enumValues.at(i) : QVariant(label));
        }
        if (!enumValues.isEmpty()) item["properties"] = enumValues;
        if (!enumLabels.isEmpty()) item["propertiesI18n"] = enumLabels;
        if (!enumSubConfigPaths.isEmpty()) item["enumSubConfigPaths"] = enumSubConfigPaths;

        QVariantMap listConstraints = d->readDBusValue(properties.value("ListConstrain")).toMap();
        item["allowModifierLess"] =
            listConstraints.value("AllowModifierLess").toString() == QStringLiteral("True");
        item["allowModifierOnly"] =
            listConstraints.value("AllowModifierOnly").toString() == QStringLiteral("True");
        if (properties.contains("AllowModifierLess")) {
            item["allowModifierLess"] = properties.value("AllowModifierLess").toString() == QStringLiteral("True");
        }
        if (properties.contains("AllowModifierOnly")) {
            item["allowModifierOnly"] = properties.value("AllowModifierOnly").toString() == QStringLiteral("True");
        }
        if (properties.contains("ListDisplayOption")) {
            item["listDisplayOption"] = properties.value("ListDisplayOption").toString();
        }
        if (properties.contains("Tooltip")) {
            item["tooltip"] = properties.value("Tooltip").toString();
        }
        item["subOptionAllowModifierLess"] =
            editorProperties.value("AllowModifierLess").toString() == QStringLiteral("True");
        item["subOptionAllowModifierOnly"] =
            editorProperties.value("AllowModifierOnly").toString() == QStringLiteral("True");
        if (editorProperties.contains("IntMin"))
            item["subOptionIntMin"] = editorProperties.value("IntMin").toInt();
        if (editorProperties.contains("IntMax"))
            item["subOptionIntMax"] = editorProperties.value("IntMax").toInt();
        if (editorProperties.contains("Tooltip"))
            item["subOptionTooltip"] = editorProperties.value("Tooltip").toString();

        // Integer min/max
        if (option.type() == "Integer") {
            bool maxOk = false;
            const int maxVal = properties.contains("IntMax")
                ? properties.value("IntMax").toInt(&maxOk)
                : std::numeric_limits<int>::max();
            bool minOk = false;
            const int minVal = properties.contains("IntMin")
                ? properties.value("IntMin").toInt(&minOk)
                : std::numeric_limits<int>::min();
            item["intMax"] = maxOk || !properties.contains("IntMax")
                ? maxVal : std::numeric_limits<int>::max();
            item["intMin"] = minOk || !properties.contains("IntMin")
                ? minVal : std::numeric_limits<int>::min();
        }

        // External program URI
        if (properties.contains("External")) {
            item["external"] = properties["External"].toString();
        }

        // LaunchSubConfig URI
        if (properties.contains("LaunchSubConfig")) {
            item["launchSubConfig"] = properties["LaunchSubConfig"].toString();
        }

        // Fcitx encodes font/color/enum hints as String properties. Map the
        // editor type without changing the raw wire type or stored value.
        if (option.type() == QLatin1String("String")) {
            // Keep the same type selection as the legacy editor: String
            // properties Font/IsEnum select specialized editors; Color does
            // not override a String option (native Color has type "Color").
            if (properties.value("Font").toBool()) {
                item["type"] = QStringLiteral("Font");
            } else if (properties.value("IsEnum").toBool()) {
                item["type"] = QStringLiteral("Enum");
            }
        }
        item["font"] = properties.value("Font").toBool();
        item["color"] = properties.value("Color").toBool();
    }

    return item;
}

QVariantList Fcitx5ConfigProxy::configOptions(const QString &typeName, bool all) const
{
    qCDebug(proxy) << "Entering configOptions for type" << typeName << "all:" << all;
    QVariantList list;
    for (const auto &configType : d->configTypes) {
        if (configType.name() != typeName)
            continue;
        for (const auto &option : configType.options()) {
            // Do not hide options by name here. The two global hotkey settings
            // are customized in the global shortcut page, but identically
            // named options in input-method/addon config pages are ordinary
            // settings and the legacy config editor displayed them.
            auto currentValue = value(typeName + "/" + option.name());
            QVariantMap item = extractOptionProperties(option, currentValue, d);
            const QString nestedType = item.value("subOptionEditorType").toString();
            for (const auto &describedType : d->configTypes) {
                if (describedType.name() == nestedType) {
                    item["subOptionIsConfig"] = true;
                    break;
                }
            }
            for (const auto &describedType : d->configTypes) {
                if (describedType.name() == option.type()) {
                    item["isConfigOption"] = true;
                    break;
                }
            }
            list.append(item);
        }
        break;
    }
    qCDebug(proxy) << "Exiting configOptions with" << list.size() << "items";
    return list;
}

QVariant Fcitx5ConfigProxy::configOption(const QString &typeName, const QString &optionName) const
{
    qCDebug(proxy) << "Entering configOption for type" << typeName << "option:" << optionName;
    QVariantMap item;
    for (const auto &configType : d->configTypes) {
        if (configType.name() != typeName)
            continue;
        for (const auto &option : configType.options()) {
            if (option.name() != optionName)
                continue;
            auto currentValue = value(typeName + "/" + option.name());
            item = extractOptionProperties(option, currentValue, d);
            break;
        }
        break;
    }
    qCDebug(proxy) << "Exiting configOption with item" << item;
    return item;
}

QVariantList Fcitx5ConfigProxy::configDefaultOptions(const QString &typeName) const
{
    QVariantList defaults;
    for (const auto &configType : d->configTypes) {
        if (configType.name() != typeName)
            continue;
        for (const auto &option : configType.options()) {
            const auto rawDefault = d->readDBusValue(option.defaultValue().variant());
            defaults.append(extractOptionProperties(option, rawDefault, d));
        }
        break;
    }
    return defaults;
}


QString Fcitx5ConfigProxy::serializeFont(const QFont &font) const
{
    return deepin::fcitx5configtool::serializeFont(font);
}

QFont Fcitx5ConfigProxy::deserializeFont(const QString &text) const
{
    return deepin::fcitx5configtool::deserializeFont(text);
}

void Fcitx5ConfigProxy::requestConfig(bool sync, bool fromSave)
{
    qCDebug(proxy) << "Entering requestConfig for path" << d->path << "with sync" << sync << "fromSave" << fromSave;
    if (!d->connection_->controller()) {
        qCWarning(proxy) << "DBus controller not available for requestConfig";
        return;
    }
    auto call = d->connection_->controller()->GetConfig(d->path);
    auto watcher = new QDBusPendingCallWatcher(call, this);
    if (fromSave) {
        watcher->setProperty("saveTriggered", true);
    }
    connect(watcher,
            &QDBusPendingCallWatcher::finished,
            this,
            &Fcitx5ConfigProxy::onRequestConfigFinished);
    if (sync) {
        qCDebug(proxy) << "Waiting for requestConfig to finish";
        watcher->waitForFinished();
    }
    qCDebug(proxy) << "Exiting requestConfig";
}

void Fcitx5ConfigProxy::onRequestConfigFinished(QDBusPendingCallWatcher *watcher)
{
    qCDebug(proxy) << "Entering onRequestConfigFinished for path" << d->path;
    watcher->deleteLater();
    QDBusPendingReply<QDBusVariant, fcitx::FcitxQtConfigTypeList> reply = *watcher;
    if (reply.isError()) {
        qCWarning(proxy) << "Failed to get config for path" << d->path << "Error:" << reply.error();
        return;
    }
    qCInfo(proxy) << "Successfully received config for path:" << d->path;
    d->configTypes = reply.argumentAt<1>();

    auto value = reply.argumentAt<0>().variant();
    QVariantMap allMap;
    allMap = d->readDBusValue(value).toMap();
    std::swap(d->configValue, allMap);

    bool wasSaveTriggered = watcher->property("saveTriggered").toBool();
    if (wasSaveTriggered) {
        m_saveTriggered = true;
        Q_EMIT saveTriggeredChanged();
    }
    Q_EMIT requestConfigFinished();
    if (wasSaveTriggered) {
        m_saveTriggered = false;
        Q_EMIT saveTriggeredChanged();
    }
    qCDebug(proxy) << "Exiting onRequestConfigFinished";
}

QVariant Fcitx5ConfigProxy::value(const QString &path) const
{
    qCDebug(proxy) << "Entering value for path:" << path;
    return resolveConfigValue(d->configValue, path);
}

void Fcitx5ConfigProxy::setValue(const QString &path, const QVariant &value, bool isKey)
{
    qCDebug(proxy) << "Setting value for config path:" << path << "isKey:" << isKey;
    if (value == this->value(path)) {
        qCDebug(proxy) << "Value unchanged, skipping update for path:" << path;
        return;
    }
    if (isKey) {
        qCDebug(proxy) << "Formatting keys for path:" << path;
        // Distinguish key-list (list of key lists) from single key (list of strings)
        QVariantList vlist = value.toList();
        bool isKeyList = false;
        if (!vlist.isEmpty()) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            isKeyList = (vlist.first().typeId() == QMetaType::QVariantList ||
                         vlist.first().typeId() == QMetaType::QStringList);
#else
            isKeyList = (vlist.first().type() == QVariant::List ||
                         vlist.first().type() == QVariant::StringList);
#endif
        }
        if (isKeyList) {
            // Key-list: serialize each shortcut and store as a QVariantMap
            QVariantMap keyMap;
            for (int i = 0; i < vlist.size(); ++i) {
                keyMap[QString::number(i)] = d->formatKeys(vlist[i].toStringList());
            }
            applyConfigValue(d->configValue, path, keyMap);
        } else {
            auto keys = d->formatKeys(value.toStringList());
            applyConfigValue(d->configValue, path, keys);
        }
    } else {
        qCDebug(proxy) << "Writing value for path:" << path;
        applyConfigValue(d->configValue, path, value);
    }
    d->timer->start();
    qCDebug(proxy) << "Exiting setValue";
}


void Fcitx5ConfigProxy::setConfigOptionValue(const QString &path,
                                             const QVariant &value,
                                             const QString &optionType)
{
    QVariant wireValue;
    if (optionType == QLatin1String("Key")) {
        wireValue = d->formatKeys(value.toStringList());
    } else if (optionType == QLatin1String("List|Key")) {
        wireValue = updateIndexedShortcutList(
            this->value(path), value.toList(),
            [this](const QString &shortcut) { return d->formatKey(shortcut); },
            [this](const QStringList &shortcut) { return d->formatKeys(shortcut); });
    } else if (optionType.startsWith(QLatin1String("List|"))) {
        // Fcitx stores list items under numeric keys in a nested map, not as a
        // QVariantList. Start from the original map so any non-index metadata
        // survives editing this list; replace only the indexed list elements.
        QVariantMap indexed = this->value(path).toMap();
        for (auto it = indexed.begin(); it != indexed.end();) {
            bool ok = false;
            const int index = it.key().toInt(&ok);
            if (ok && QString::number(index) == it.key())
                it = indexed.erase(it);
            else
                ++it;
        }

        const QVariantList values = value.toList();
        int outputIndex = 0;
        for (int i = 0; i < values.size(); ++i) {
            const QString key = QString::number(outputIndex);
            const QVariant oldElement = this->value(path + QLatin1Char('/') + QString::number(i));
            if (values.at(i).typeId() == QMetaType::QVariantMap) {
                // Merge nested edits against the original item so fields
                // the user did not change retain their exact QVariant
                // types, including unknown fields not described by QML.
                indexed[key] = mergeConfigValuePreservingUnchanged(oldElement,
                                                                     values.at(i)).toMap();
            } else if (oldElement.isValid() &&
                       oldElement.toString() == values.at(i).toString()) {
                // Keep untouched scalar entries' original QVariant type.
                indexed[key] = oldElement;
            } else {
                // Legacy scalar list sub-options use strings in the
                // numeric-keyed configuration map.
                indexed[key] = values.at(i).toString();
            }
            ++outputIndex;
        }
        wireValue = indexed;
    } else {
        const bool isNestedConfig = std::any_of(
            d->configTypes.cbegin(), d->configTypes.cend(),
            [&optionType](const fcitx::FcitxQtConfigType &type) {
                return type.name() == optionType;
            });
        if (isNestedConfig) {
            // Legacy ConfigWidget recursively edited options for declared
            // config types. Merge the edited subtree instead of stringifying
            // it, retaining untouched and unknown nested fields.
            wireValue = mergeConfigValuePreservingUnchanged(this->value(path), value);
        } else {
            // The old config editor wrote scalar option values as strings.
            wireValue = value.toString();
        }
    }

    if (wireValue == this->value(path)) {
        return;
    }
    applyConfigValue(d->configValue, path, wireValue);
}

void Fcitx5ConfigProxy::save()
{
    qCDebug(proxy) << "Entering save for path:" << d->path;
    if (!d->connection_->controller()) {
        qCWarning(proxy) << "DBus controller not available for save";
        Q_EMIT saveFinished(false);
        return;
    }

    QDBusVariant var(d->configValue);
    auto call = d->connection_->controller()->SetConfig(d->path, var);
    auto watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (watcher->isError()) {
            qCWarning(proxy) << "Failed to save config:" << watcher->error().message();
            Q_EMIT saveFinished(false);
            return;
        }
        requestConfig(false, true);
        Q_EMIT saveFinished(true);
    });
    qCDebug(proxy) << "Exiting save";
}
