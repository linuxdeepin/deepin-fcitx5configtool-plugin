// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "languageutil.h"

#include <QLocale>
#include <QLoggingCategory>
#include <unicode/uloc.h>
#include <unicode/ustring.h>

Q_LOGGING_CATEGORY(fcitx5LanguageUtil, "fcitx5.configtool.languageutil")

namespace deepin {
namespace fcitx5configtool {

QString languageName(const QString &langCode)
{
    qCDebug(fcitx5LanguageUtil) << "languageName called for langCode:" << langCode;

    if (langCode.isEmpty()) {
        return QString();
    }

    if (langCode == "*") {
        return QString();
    }

    QByteArray localeId = langCode.toUtf8();

    UErrorCode status = U_ZERO_ERROR;
    int32_t resultLen = 0;
    UChar resultBuffer[256];

    resultLen = uloc_getDisplayName(localeId.constData(), QLocale().name().toUtf8().constData(),
                                    resultBuffer, 256, &status);

    if (U_SUCCESS(status) && resultLen > 0) {
        QString displayName = QString::fromUtf16(resultBuffer, resultLen);
        if (!displayName.isEmpty()) {
            return displayName;
        }
    }

    QString nativeName = QLocale(langCode).nativeLanguageName();
    if (!nativeName.isEmpty()) {
        return nativeName;
    }

    qCWarning(fcitx5LanguageUtil) << "Could not resolve language name for:" << langCode;
    return QString();
}

}   // namespace fcitx5configtool
}   // namespace deepin
