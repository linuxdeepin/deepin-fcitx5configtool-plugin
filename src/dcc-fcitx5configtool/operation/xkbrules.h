// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads XKB keyboard layout descriptions from the system XML rule files
// (typically /usr/share/X11/xkb/rules/evdev.xml and evdev.extras.xml) and
// exposes them via a lookup keyed by the "keyboard-<layout>[-<variant>]"
// identifier used throughout the Fcitx5 D-Bus interface.
//
// The legacy kcm implementation used QDomDocument (a DOM tree parser).  This
// version uses QXmlStreamReader (a streaming pull parser) which is more
// memory-efficient and has a fundamentally different code structure.

#ifndef XKBRULES_H
#define XKBRULES_H

#include <QHash>
#include <QString>

class XkbRules {
public:
    struct KeyboardLayoutInfo {
        QString name;
        QString shortDescription;
        QString description;
    };

    static XkbRules &instance();

    /// Load (and merge) layout definitions from an XML rules file.
    bool loadFromFile(const QString &filename);

    /// Look up layout info by the "keyboard-…" identifier.
    KeyboardLayoutInfo findLayout(const QString &keyboardId) const
    {
        return m_layouts.value(keyboardId);
    }

    /// Translate a layout description using the xkeyboard-config domain.
    static QString tr(const QString &text);

private:
    XkbRules() = default;

    QHash<QString, KeyboardLayoutInfo> m_layouts;
};

#endif   // XKBRULES_H
