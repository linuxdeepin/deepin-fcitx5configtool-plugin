// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../operation/configvariantutil.h"
#include "../operation/fcitx5font.h"

#include <QtTest>

using namespace deepin::fcitx5configtool;


class ConfigVariantUtilTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void applyConfigValuePreservesSiblings()
    {
        QVariantMap original{
            {QStringLiteral("Group"), QVariantMap{
                {QStringLiteral("untouched"), QStringLiteral("keep")},
                {QStringLiteral("edited"), QStringLiteral("old")}}}};

        applyConfigValue(original, QStringLiteral("Group/edited"), QStringLiteral("new"));

        const auto group = original.value(QStringLiteral("Group")).toMap();
        QCOMPARE(group.value(QStringLiteral("untouched")).toString(), QStringLiteral("keep"));
        QCOMPARE(group.value(QStringLiteral("edited")).toString(), QStringLiteral("new"));
    }

    void mergePreservesUnchangedTypesAndUnknownFields()
    {
        const QVariantMap original{
            {QStringLiteral("count"), QVariant::fromValue<quint32>(12)},
            {QStringLiteral("enabled"), QStringLiteral("True")},
            {QStringLiteral("unknown"), QVariantMap{{QStringLiteral("opaque"), QByteArray("x")}}},
            {QStringLiteral("items"), QVariantList{QVariant::fromValue<qint64>(9), QStringLiteral("old")}}};

        // Simulate a QVariantMap round-tripped through JavaScript/QML, where
        // integer values commonly return as doubles and unknown fields might
        // be omitted by a config page that does not describe them.
        const QVariantMap edited{
            {QStringLiteral("count"), QVariant(12.0)},
            {QStringLiteral("enabled"), QStringLiteral("False")},
            {QStringLiteral("items"), QVariantList{QVariant(9.0), QStringLiteral("new")}}};

        const QVariantMap merged = mergeConfigValuePreservingUnchanged(original, edited).toMap();
        QCOMPARE(merged.value(QStringLiteral("count")).metaType().id(), QMetaType::UInt);
        QCOMPARE(merged.value(QStringLiteral("enabled")).toString(), QStringLiteral("False"));
        QCOMPARE(merged.value(QStringLiteral("unknown")).toMap()
                     .value(QStringLiteral("opaque")).metaType().id(), QMetaType::QByteArray);
        const QVariantList items = merged.value(QStringLiteral("items")).toList();
        QCOMPARE(items.at(0).metaType().id(), QMetaType::LongLong);
        QCOMPARE(items.at(0).toLongLong(), qint64(9));
        QCOMPARE(items.at(1).toString(), QStringLiteral("new"));
    }

    void fontParsingMatchesLegacyFallbacks()
    {
        const QFont emptyFont = deserializeFont(QString());
        QCOMPARE(emptyFont.pointSize(), 9);

        const QFont invalidSize = deserializeFont(QStringLiteral("Noto Sans Bold Italic 0"));
        QCOMPARE(invalidSize.family(), QStringLiteral("Noto Sans"));
        QCOMPARE(invalidSize.pointSize(), 9);
        QCOMPARE(invalidSize.weight(), QFont::Bold);
        QCOMPARE(invalidSize.style(), QFont::StyleItalic);

        QFont styled(QStringLiteral("Noto Sans"));
        styled.setStyle(QFont::StyleItalic);
        styled.setWeight(QFont::Bold);
        styled.setPointSize(12);
        QCOMPARE(serializeFont(styled), QStringLiteral("Noto Sans Italic Bold 12"));
    }

    void legacyShortcutProjectionMatchesOriginalComboOptions()
    {
        const QVariantList bindings{
            QVariant::fromValue(QStringList{QStringLiteral("Ctrl"), QStringLiteral("Shift_L")}),
            QVariant::fromValue(QStringList{QStringLiteral("Control"), QStringLiteral("Shift"),
                                           QStringLiteral("Control_L")})};
        const QVariant projected = legacyShortcutProjection(bindings);
        QCOMPARE(projected.metaType().id(), QMetaType::QStringList);
        QCOMPARE(projected.toStringList(), QStringList({QStringLiteral("Ctrl"), QStringLiteral("Shift_L")}));
        QCOMPARE(bindings.size(), 2); // Projection must not mutate source data.

        const QVariantList explicitNone{QVariant::fromValue(QStringList{QString()})};
        QCOMPARE(legacyShortcutProjection(explicitNone).toStringList(), QStringList({QString()}));
        QVERIFY(!legacyShortcutProjection(QVariantList{}).isValid());
    }

    void indexedShortcutUpdateCompactsRowsAndPreservesUntouchedWireData()
    {
        const QVariantMap original{
            {QStringLiteral("0"), QByteArray("Control+Shift_L")},
            {QStringLiteral("1"), QStringLiteral("Alt_L")},
            {QStringLiteral("vendor-metadata"), QVariant::fromValue<quint32>(17)},
            {QStringLiteral("03"), QStringLiteral("not-an-index")}};
        const QVariantList edited{
            QVariant::fromValue(QStringList{QStringLiteral("Ctrl"), QStringLiteral("Shift_L")}),
            QVariant::fromValue(QStringList{QString()}), // Empty capture row is not persisted.
            QVariant::fromValue(QStringList{QStringLiteral("Meta"), QStringLiteral("K")})};

        const auto displayFormatter = [](const QString &wire) {
            if (wire == QLatin1String("Control+Shift_L"))
                return QStringList{QStringLiteral("Ctrl"), QStringLiteral("Shift_L")};
            if (wire == QLatin1String("Alt_L"))
                return QStringList{QStringLiteral("Alt_L")};
            return QStringList{wire};
        };
        const auto wireFormatter = [](const QStringList &keys) {
            return keys.join(QLatin1Char('+'));
        };
        const QVariantMap updated = updateIndexedShortcutList(
            original, edited, displayFormatter, wireFormatter);

        QCOMPARE(updated.value(QStringLiteral("0")).metaType().id(), QMetaType::QByteArray);
        QCOMPARE(updated.value(QStringLiteral("0")).toByteArray(), QByteArray("Control+Shift_L"));
        QCOMPARE(updated.value(QStringLiteral("1")).toString(), QStringLiteral("Meta+K"));
        QVERIFY(!updated.contains(QStringLiteral("2")));
        QCOMPARE(updated.value(QStringLiteral("vendor-metadata")).metaType().id(), QMetaType::UInt);
        QCOMPARE(updated.value(QStringLiteral("vendor-metadata")).toUInt(), 17u);
        QCOMPARE(updated.value(QStringLiteral("03")).toString(), QStringLiteral("not-an-index"));
    }

    void indexedShortcutUpdateClearsBindingsWhenAllRowsAreEmpty()
    {
        const QVariantMap original{
            {QStringLiteral("0"), QStringLiteral("Control_L")},
            {QStringLiteral("1"), QStringLiteral("Shift_L")},
            {QStringLiteral("metadata"), QStringLiteral("keep")}};
        const QVariantList edited{
            QVariant::fromValue(QStringList{QString()}),
            QVariant::fromValue(QStringList{})};
        const QVariantMap updated = updateIndexedShortcutList(
            original, edited,
            [](const QString &wire) { return QStringList{wire}; },
            [](const QStringList &keys) { return keys.join(QLatin1Char('+')); });

        QVERIFY(!updated.contains(QStringLiteral("0")));
        QVERIFY(!updated.contains(QStringLiteral("1")));
        QCOMPARE(updated.value(QStringLiteral("metadata")).toString(), QStringLiteral("keep"));
    }

    void mergeKeepsStringListRepresentation()
    {
        const QVariant original = QStringList{QStringLiteral("Ctrl"), QStringLiteral("Shift")};
        const QVariant edited = QVariantList{QStringLiteral("Ctrl"), QStringLiteral("Shift")};
        const QVariant merged = mergeConfigValuePreservingUnchanged(original, edited);
        QCOMPARE(merged.metaType().id(), QMetaType::QStringList);
        QCOMPARE(merged.toStringList(), QStringList({QStringLiteral("Ctrl"), QStringLiteral("Shift")}));
    }
};

QTEST_GUILESS_MAIN(ConfigVariantUtilTest)
#include "configvariantutil_test.moc"
