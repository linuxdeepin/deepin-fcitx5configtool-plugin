// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The font string format used by Fcitx5 follows the Pango convention:
//   "<family> [<weight>] [<style>] <size>"
// where <size> is always the last whitespace-separated token and must be a
// positive integer.  <weight> and <style> are optional, order-insensitive
// keywords drawn from a fixed vocabulary.
//
// This implementation differs from the legacy kcm helper in that it uses
// static lookup tables indexed by the raw token (no macro-based switch) and
// performs a single forward scan rather than repeated pop_back operations.

#include "fcitx5font.h"

#include <QHash>
#include <QLoggingCategory>
#include <QStringList>

Q_LOGGING_CATEGORY(fcitx5Font, "fcitx5.configtool.font")

namespace deepin {
namespace fcitx5configtool {

namespace {

// Pango weight keywords → QFont::Weight.  Multiple spellings may map to the
// same Qt weight, matching the convention used by fontconfig / Pango.
const QHash<QString, QFont::Weight> &weightTable()
{
    static const QHash<QString, QFont::Weight> table = {
        {QStringLiteral("Thin"),         QFont::Thin},
        {QStringLiteral("Ultra-Light"),  QFont::Thin},
        {QStringLiteral("Extra-Light"),  QFont::ExtraLight},
        {QStringLiteral("Light"),        QFont::Light},
        {QStringLiteral("Semi-Light"),   QFont::Light},
        {QStringLiteral("Demi-Light"),   QFont::Light},
        {QStringLiteral("Book"),         QFont::Light},
        {QStringLiteral("Regular"),      QFont::Normal},
        {QStringLiteral("Medium"),       QFont::Medium},
        {QStringLiteral("Semi-Bold"),    QFont::Medium},
        {QStringLiteral("Demi-Bold"),    QFont::DemiBold},
        {QStringLiteral("Bold"),         QFont::Bold},
        {QStringLiteral("Ultra-Bold"),   QFont::Bold},
        {QStringLiteral("Extra-Bold"),   QFont::ExtraBold},
        {QStringLiteral("Black"),        QFont::Black},
        {QStringLiteral("Ultra-Black"),  QFont::Black},
        {QStringLiteral("Extra-Black"),  QFont::Black},
    };
    return table;
}

const QHash<QString, QFont::Style> &styleTable()
{
    static const QHash<QString, QFont::Style> table = {
        {QStringLiteral("Italic"),  QFont::StyleItalic},
        {QStringLiteral("Oblique"), QFont::StyleOblique},
    };
    return table;
}

// Reverse lookup: QFont::Weight → canonical Pango keyword.
QString weightToString(QFont::Weight w)
{
    switch (w) {
    case QFont::Thin:       return QStringLiteral("Thin");
    case QFont::ExtraLight: return QStringLiteral("Extra-Light");
    case QFont::Light:      return QStringLiteral("Light");
    case QFont::Medium:     return QStringLiteral("Medium");
    case QFont::DemiBold:   return QStringLiteral("Demi-Bold");
    case QFont::Bold:       return QStringLiteral("Bold");
    case QFont::ExtraBold:  return QStringLiteral("Extra-Bold");
    case QFont::Black:      return QStringLiteral("Black");
    default:                return {};
    }
}

QString styleToString(QFont::Style s)
{
    switch (s) {
    case QFont::StyleItalic:  return QStringLiteral("Italic");
    case QFont::StyleOblique: return QStringLiteral("Oblique");
    default:                  return {};
    }
}

}   // anonymous namespace

QFont deserializeFont(const QString &text)
{
    const auto tokens = text.split(' ', Qt::SkipEmptyParts);
    // Match the old parseFont fallback: an empty or invalid font string still
    // yields a normal 9pt font rather than an uninitialized QFont.
    // Last token is consumed as a size whenever it parses as an integer; only
    // positive values replace the 9pt fallback.
    int pointSize = 9;
    int familyEnd = tokens.size();   // exclusive bound for family tokens
    if (!tokens.isEmpty()) {
        bool ok = false;
        const auto parsed = tokens.last().toInt(&ok);
        if (ok) {
            if (parsed > 0)
                pointSize = parsed;
            --familyEnd;
        }
    }

    QFont::Weight weight = QFont::Normal;
    QFont::Style style = QFont::StyleNormal;

    // Scan weight/style keywords from the end of the family region backward.
    while (familyEnd > 0) {
        const auto &tok = tokens.at(familyEnd - 1);
        if (const auto it = weightTable().constFind(tok); it != weightTable().constEnd()) {
            weight = it.value();
            --familyEnd;
        } else if (const auto it = styleTable().constFind(tok); it != styleTable().constEnd()) {
            style = it.value();
            --familyEnd;
        } else {
            break;
        }
    }

    const auto family = tokens.mid(0, familyEnd).join(' ');

    QFont font;
    font.setFamily(family);
    font.setWeight(weight);
    font.setStyle(style);
    font.setPointSize(pointSize);
    return font;
}

QString serializeFont(const QFont &font)
{
    QStringList parts;
    parts << font.family();

    // Preserve the legacy fontToString token order: style, then weight.
    const auto s = styleToString(font.style());
    if (!s.isEmpty()) {
        parts << s;
    }
    const auto w = weightToString(font.weight());
    if (!w.isEmpty()) {
        parts << w;
    }
    parts << QString::number(font.pointSize());
    return parts.join(' ');
}

}   // namespace fcitx5configtool
}   // namespace deepin
