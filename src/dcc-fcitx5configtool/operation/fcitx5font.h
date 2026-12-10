// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Font string ↔ QFont conversion utilities for the DCC Fcitx5 config plugin.
// Fcitx5 stores font preferences as a single space-delimited string whose
// last token is the point size, optional preceding tokens encode weight and
// style, and the remaining tokens form the family name.  This implementation
// uses a token-based parser with lookup tables that match the Pango/Fcitx5
// font string convention.

#ifndef FCITX5FONT_H
#define FCITX5FONT_H

#include <QFont>
#include <QString>

namespace deepin {
namespace fcitx5configtool {

/// Parse a Fcitx5 font string (e.g. "Sans Bold Italic 12") into a QFont.
/// Unrecognised trailing tokens are treated as part of the family name.
QFont deserializeFont(const QString &text);

/// Serialise a QFont back into a Fcitx5 font string.
QString serializeFont(const QFont &font);

}   // namespace fcitx5configtool
}   // namespace deepin

#endif   // FCITX5FONT_H
