// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This utility provides path-based traversal and mutation of Fcitx5
// configuration trees stored as nested QVariantMaps (as returned by the
// Fcitx5 D-Bus interface).  The implementation is purpose-built for the
// DCC plugin's config session and does not derive from any external source.

#ifndef CONFIGVARIANTUTIL_H
#define CONFIGVARIANTUTIL_H

#include <QString>
#include <QVariant>
#include <QVariantMap>

#include <functional>

namespace deepin {
namespace fcitx5configtool {

/// Merge a QML-edited value with its original recursively, retaining exact
/// original QVariant values/types for unchanged fields and unknown map keys.
QVariant mergeConfigValuePreservingUnchanged(const QVariant &original,
                                             const QVariant &edited);

/// Adapt a formatted key-list value to the original proxy's first-binding
/// display projection. Returns an invalid QVariant when index 0 is absent;
/// an explicit empty binding remains a one-element QStringList containing "".
QVariant legacyShortcutProjection(const QVariant &value);

/// Rebuild a numeric-keyed shortcut list from UI bindings. Empty capture rows
/// are omitted, numeric entries are compacted, and non-numeric metadata plus
/// unchanged wire values are preserved.
QVariantMap updateIndexedShortcutList(
    const QVariant &original,
    const QVariantList &editedBindings,
    const std::function<QStringList(const QString &)> &displayFormatter,
    const std::function<QString(const QStringList &)> &wireFormatter);

/// Resolve a slash-separated path inside a nested configuration variant.
/// Returns an invalid QVariant when any path segment is absent.
QVariant resolveConfigValue(const QVariant &root, const QString &path);

/// Convenience wrapper: resolve the path and interpret the result as a
/// boolean ("True" => true, anything else => false).
bool configBool(const QVariantMap &map, const QString &path);

/// Convenience wrapper: resolve the path and return the string form.
QString configString(const QVariantMap &map, const QString &path);

/// Write *value* at the given slash-separated path inside *map*,
/// creating intermediate maps as needed.  Existing sibling keys are
/// preserved.
void applyConfigValue(QVariantMap &map, const QString &path, const QVariant &value);

}   // namespace fcitx5configtool
}   // namespace deepin

#endif   // CONFIGVARIANTUTIL_H
