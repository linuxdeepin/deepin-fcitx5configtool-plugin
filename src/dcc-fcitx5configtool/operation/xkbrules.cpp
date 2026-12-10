// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Streaming XML parser for XKB rule files.  Uses QXmlStreamReader instead
// of the QDomDocument tree parser employed by the legacy kcm code, giving a
// different code structure and lower memory footprint.

#include "xkbrules.h"

#include <QFile>
#include <QLoggingCategory>
#include <QXmlStreamReader>
#include <libintl.h>

Q_LOGGING_CATEGORY(fcitx5XkbRules, "fcitx5.configtool.xkbrule")

namespace {

constexpr const char *XKB_RULES_DIR = "/usr/share/X11/xkb/rules/";
constexpr const char *DEFAULT_RULES_NAME = "evdev";

// Read the text content of the *current* element, advancing the reader past
// the matching end element.  Returns an empty string on error.
QString readElementText(QXmlStreamReader &reader)
{
    return reader.readElementText(QXmlStreamReader::SkipChildElements);
}

// Skip the entire subtree rooted at the current start element.
void skipSubtree(QXmlStreamReader &reader)
{
    reader.skipCurrentElement();
}

}   // anonymous namespace

XkbRules &XkbRules::instance()
{
    static XkbRules rules;
    static bool initialized = false;
    if (!initialized) {
        initialized = true;
        const QString dir = QString::fromLatin1(XKB_RULES_DIR);
        rules.loadFromFile(QStringLiteral("%1/%2.xml").arg(dir, DEFAULT_RULES_NAME));
        rules.loadFromFile(QStringLiteral("%1/%2.extras.xml").arg(dir, DEFAULT_RULES_NAME));
    }
    return rules;
}

bool XkbRules::loadFromFile(const QString &filename)
{
    qCDebug(fcitx5XkbRules) << "Loading XKB rules file:" << filename;

    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCWarning(fcitx5XkbRules) << "Failed to open XKB rules file:" << filename
                                  << "error:" << file.errorString();
        return false;
    }

    QXmlStreamReader reader(&file);
    int layoutCount = 0;

    // Navigate to <layoutList> at any nesting depth.
    while (reader.readNextStartElement()) {
        if (reader.name() == QLatin1String("layoutList")) {
            break;
        }
        skipSubtree(reader);
    }

    if (reader.name() != QLatin1String("layoutList")) {
        qCWarning(fcitx5XkbRules) << "No <layoutList> element found in" << filename;
        return false;
    }

    // Iterate <layout> children of <layoutList>.
    while (reader.readNextStartElement()) {
        if (reader.name() != QLatin1String("layout")) {
            skipSubtree(reader);
            continue;
        }

        ++layoutCount;
        QString layoutName;
        QString layoutShortDesc;
        QString layoutDesc;

        // Collect configItem + variantList inside <layout>.
        while (reader.readNextStartElement()) {
            if (reader.name() == QLatin1String("configItem")) {
                while (reader.readNextStartElement()) {
                    const auto tag = reader.name();
                    if (tag == QLatin1String("name")) {
                        layoutName = readElementText(reader);
                    } else if (tag == QLatin1String("shortDescription")) {
                        layoutShortDesc = readElementText(reader);
                    } else if (tag == QLatin1String("description")) {
                        layoutDesc = readElementText(reader);
                    } else {
                        skipSubtree(reader);
                    }
                }
            } else if (reader.name() == QLatin1String("variantList")) {
                // Process <variant> entries.
                while (reader.readNextStartElement()) {
                    if (reader.name() != QLatin1String("variant")) {
                        skipSubtree(reader);
                        continue;
                    }
                    QString vName;
                    QString vShortDesc;
                    QString vDesc;
                    while (reader.readNextStartElement()) {
                        if (reader.name() != QLatin1String("configItem")) {
                            skipSubtree(reader);
                            continue;
                        }
                        while (reader.readNextStartElement()) {
                            const auto vtag = reader.name();
                            if (vtag == QLatin1String("name")) {
                                vName = readElementText(reader);
                            } else if (vtag == QLatin1String("shortDescription")) {
                                vShortDesc = readElementText(reader);
                            } else if (vtag == QLatin1String("description")) {
                                vDesc = readElementText(reader);
                            } else {
                                skipSubtree(reader);
                            }
                        }
                    }
                    const auto key = QStringLiteral("keyboard-%1-%2").arg(layoutName, vName);
                    m_layouts.insert(key, {layoutName, vShortDesc, vDesc});
                }
            } else {
                skipSubtree(reader);
            }
        }

        const auto baseKey = QStringLiteral("keyboard-%1").arg(layoutName);
        m_layouts.insert(baseKey, {layoutName, layoutShortDesc, layoutDesc});
    }

    if (reader.hasError()) {
        qCWarning(fcitx5XkbRules) << "XML parse error in" << filename << ":" << reader.errorString();
    }

    qCDebug(fcitx5XkbRules) << "Loaded" << layoutCount << "layouts from" << filename;
    return true;
}

QString XkbRules::tr(const QString &text)
{
    return dgettext("xkeyboard-config", text.toStdString().data());
}
