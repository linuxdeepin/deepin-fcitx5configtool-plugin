// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Path-based access helpers for Fcitx5 configuration trees.
//
// Fcitx5 exposes configuration as nested QVariantMaps over D-Bus.  Instead
// of recursive descent (which the legacy kcm code used), this implementation
// walks the path iteratively, which is easier to reason about and avoids
// deep call chains on heavily nested configs.

#include "configvariantutil.h"

#include <QDBusArgument>
#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(fcitx5ConfigVariantUtil, "fcitx5.configtool.configvariantutil")

namespace deepin {
namespace fcitx5configtool {

namespace {

/// Unwrap a QVariant that may hold a QDBusArgument or a plain QVariantMap
/// into a QVariantMap.  Returns an empty map when the variant is neither.
QVariantMap unwrapMap(const QVariant &variant)
{
    if (variant.canConvert<QDBusArgument>()) {
        QVariantMap result;
        const auto arg = qvariant_cast<QDBusArgument>(variant);
        arg >> result;
        return result;
    }
    if (variant.canConvert<QVariantMap>()) {
        return variant.toMap();
    }
    return {};
}

bool isVariantMap(const QVariant &value)
{
    return value.typeId() == QMetaType::QVariantMap;
}

bool isVariantList(const QVariant &value)
{
    return value.typeId() == QMetaType::QVariantList;
}

bool isVariantStringList(const QVariant &value)
{
    return value.typeId() == QMetaType::QStringList;
}

}   // anonymous namespace

QVariant mergeConfigValuePreservingUnchanged(const QVariant &original,
                                              const QVariant &edited)
{
    if (original == edited)
        return original;

    if (isVariantMap(original) && isVariantMap(edited)) {
        const QVariantMap oldMap = original.toMap();
        const QVariantMap editedMap = edited.toMap();
        QVariantMap merged = oldMap;
        for (auto it = editedMap.constBegin(); it != editedMap.constEnd(); ++it) {
            merged[it.key()] = oldMap.contains(it.key())
                ? mergeConfigValuePreservingUnchanged(oldMap.value(it.key()), it.value())
                : it.value();
        }
        return merged;
    }

    if ((isVariantList(original) || isVariantStringList(original)) &&
        (isVariantList(edited) || isVariantStringList(edited))) {
        const QVariantList oldList = original.toList();
        const QVariantList editedList = edited.toList();
        QVariantList merged;
        merged.reserve(editedList.size());
        for (qsizetype i = 0; i < editedList.size(); ++i) {
            merged.append(i < oldList.size()
                ? mergeConfigValuePreservingUnchanged(oldList.at(i), editedList.at(i))
                : editedList.at(i));
        }
        if (isVariantStringList(original)) {
            QStringList result;
            for (const auto &entry : merged)
                result.append(entry.toString());
            return result;
        }
        return merged;
    }

    if (original.isValid() && edited.isValid() &&
        !isVariantMap(original) && !isVariantMap(edited) &&
        !isVariantList(original) && !isVariantStringList(original) &&
        !isVariantList(edited) && !isVariantStringList(edited) &&
        original.toString() == edited.toString()) {
        return original;
    }
    return edited;
}

QVariant legacyShortcutProjection(const QVariant &value)
{
    const QVariantList bindings = value.toList();
    if (bindings.isEmpty())
        return {};
    // globalConfigOption in the original proxy exposed only index 0 of the
    // numeric map and passed that raw key through formatKey. Keep exactly that
    // first formatted binding (including {""} for an explicit empty key).
    return bindings.constFirst();
}

QVariantMap updateIndexedShortcutList(
    const QVariant &original,
    const QVariantList &editedBindings,
    const std::function<QStringList(const QString &)> &displayFormatter,
    const std::function<QString(const QStringList &)> &wireFormatter)
{
    const QVariantMap originalMap = original.toMap();
    QVariantMap result = originalMap;
    for (auto it = result.begin(); it != result.end();) {
        bool ok = false;
        const int index = it.key().toInt(&ok);
        if (ok && QString::number(index) == it.key())
            it = result.erase(it);
        else
            ++it;
    }

    int outputIndex = 0;
    for (qsizetype i = 0; i < editedBindings.size(); ++i) {
        const QStringList shortcut = editedBindings.at(i).toStringList();
        const bool isEmpty = std::all_of(
            shortcut.cbegin(), shortcut.cend(),
            [](const QString &part) { return part.trimmed().isEmpty(); });
        if (isEmpty)
            continue;

        const QString oldKey = QString::number(i);
        const QVariant oldValue = originalMap.value(oldKey);
        const QString newKey = QString::number(outputIndex++);
        if (oldValue.isValid() && displayFormatter(oldValue.toString()) == shortcut)
            result.insert(newKey, oldValue);
        else
            result.insert(newKey, wireFormatter(shortcut));
    }
    return result;
}

QVariant resolveConfigValue(const QVariant &root, const QString &path)
{
    const auto segments = path.split('/', Qt::SkipEmptyParts);
    if (segments.isEmpty()) {
        return root;
    }

    QVariant current = root;
    for (const auto &segment : segments) {
        const auto map = unwrapMap(current);
        const auto it = map.constFind(segment);
        if (it == map.constEnd()) {
            return {};
        }
        current = it.value();
    }
    return current;
}

QString configString(const QVariantMap &map, const QString &path)
{
    const auto segments = path.split('/', Qt::SkipEmptyParts);
    if (segments.isEmpty()) {
        return {};
    }

    QVariant current = map;
    for (int i = 0; i < segments.size(); ++i) {
        const auto step = unwrapMap(current);
        const auto it = step.constFind(segments[i]);
        if (it == step.constEnd()) {
            return {};
        }
        if (i + 1 == segments.size()) {
            return it->toString();
        }
        current = it.value();
    }
    return {};
}

bool configBool(const QVariantMap &map, const QString &path)
{
    return configString(map, path) == QStringLiteral("True");
}

void applyConfigValue(QVariantMap &map, const QString &path, const QVariant &value)
{
    const auto segments = path.split('/', Qt::SkipEmptyParts);
    if (segments.isEmpty()) {
        return;
    }

    QVariantMap *cursor = &map;
    for (int i = 0; i < segments.size() - 1; ++i) {
        const auto &key = segments[i];
        auto it = cursor->find(key);
        if (it == cursor->end()) {
            it = cursor->insert(key, QVariantMap());
        }
        if (it->typeId() != QMetaType::QVariantMap) {
            QVariant oldValue = it.value();
            QVariantMap wrapper;
            wrapper[QString()] = oldValue;
            *it = wrapper;
        }
        cursor = static_cast<QVariantMap *>(it->data());
    }
    (*cursor)[segments.last()] = value;
}

}   // namespace fcitx5configtool
}   // namespace deepin
